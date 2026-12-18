#include "ResidualHistory.h"

#include <QDir>
#include <QFile>

#include <algorithm>

namespace ResidualHistory {

Series parse(const QString &text) {
  Series series;
  // The field each column holds, or empty for a column that is not a residual
  QStringList columns;
  for (const QString &raw : text.split(QLatin1Char('\n'))) {
    const QString line = raw.trimmed();
    if (line.isEmpty())
      continue;
    if (line.startsWith(QLatin1Char('#'))) {
      const QStringList names = line.mid(1).split(QLatin1Char('\t'));
      if (names.isEmpty() || names.first().trimmed() != QLatin1String("Time"))
        continue;
      columns.clear();
      bool solverInfo = false;
      for (const QString &name : names)
        solverInfo = solverInfo || name.trimmed().endsWith(QLatin1String("_initial"));
      for (int i = 0; i < names.size(); ++i) {
        const QString name = names.at(i).trimmed();
        if (i == 0 || name.isEmpty())
          columns << QString();
        else if (solverInfo)
          columns << (name.endsWith(QLatin1String("_initial")) ? name.chopped(int(qstrlen("_initial"))) : QString());
        else
          columns << name;
      }
      continue;
    }
    const QStringList cells = line.split(QLatin1Char('\t'));
    bool timeRead = false;
    const double time = cells.value(0).trimmed().toDouble(&timeRead);
    if (!timeRead)
      continue;
    for (int i = 1; i < cells.size() && i < columns.size(); ++i) {
      if (columns.at(i).isEmpty())
        continue;
      bool number = false;
      const double value = cells.at(i).trimmed().toDouble(&number);
      if (!number)
        continue;
      if (!series.points.contains(columns.at(i)))
        series.order << columns.at(i);
      series.points[columns.at(i)].append(QPointF(time, value));
    }
  }
  return series;
}

namespace {

// One function object's runs, each field named with prefix before it
Series readRuns(const QDir &directory, const QString &prefix, double upTo) {
  // Each run's start, in order
  QList<QPair<double, QString>> starts;
  for (const QString &name : directory.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    bool number = false;
    const double start = name.toDouble(&number);
    if (number)
      starts.append({start, name});
  }
  std::sort(starts.begin(), starts.end(), [](const auto &a, const auto &b) { return a.first < b.first; });

  Series series;
  const auto cut = [&series](double after) {
    for (auto it = series.points.begin(); it != series.points.end(); ++it)
      it.value().erase(std::remove_if(it.value().begin(), it.value().end(), [after](const QPointF &point) { return point.x() > after; }),
                       it.value().end());
  };
  for (const auto &[start, name] : starts) {
    const QDir run(directory.filePath(name));
    for (const QString &fileName : run.entryList({QStringLiteral("*.dat")}, QDir::Files, QDir::Name)) {
      QFile file(run.filePath(fileName));
      if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        continue;
      const Series part = parse(QString::fromUtf8(file.readAll()));
      cut(start);
      for (const QString &field : part.order) {
        const QString named = prefix + field;
        if (!series.points.contains(named))
          series.order << named;
        series.points[named] += part.points.value(field);
      }
    }
  }
  cut(upTo);
  return series;
}

} // namespace

Series read(const QString &caseDirectory, double upTo) {
  const QDir postProcessing(QDir(caseDirectory).filePath(QStringLiteral("postProcessing")));
  Series series = readRuns(QDir(postProcessing.filePath(functionName())), {}, upTo);
  // A multi-region case's, postProcessing/<region>/residuals_<region>/, as <region>/<field>
  // as the log names them
  for (const QString &region : postProcessing.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
    const QDir directory(postProcessing.filePath(region + QLatin1Char('/') + functionName() + QLatin1Char('_') + region));
    if (!directory.exists())
      continue;
    const Series part = readRuns(directory, region + QLatin1Char('/'), upTo);
    for (const QString &field : part.order) {
      series.order << field;
      series.points.insert(field, part.points.value(field));
    }
  }
  return series;
}

} // namespace ResidualHistory
