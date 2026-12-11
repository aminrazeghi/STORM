#include "MonitorFiles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace MonitorFiles {

int Series::indexOf(const QString &name) const {
  for (int i = 0; i < curves.size(); ++i) {
    if (curves.at(i).name == name)
      return i;
  }
  return -1;
}

const Curve *Series::curve(const QString &name) const {
  const int index = indexOf(name);
  return index < 0 ? nullptr : &curves.at(index);
}

bool Series::isEmpty() const {
  return std::all_of(curves.cbegin(), curves.cend(), [](const Curve &curve) { return curve.points.isEmpty(); });
}

double Series::lastTime() const {
  double last = -std::numeric_limits<double>::infinity();
  for (const Curve &curve : curves) {
    if (!curve.points.isEmpty())
      last = std::max(last, curve.points.last().x());
  }
  return last;
}

void Series::append(const QString &name, double time, double value, bool secondary) {
  int index = indexOf(name);
  if (index < 0) {
    curves.append(Curve{name, {}, secondary, {}});
    index = curves.size() - 1;
  }
  curves[index].points.append(QPointF(time, value));
}

void Series::merge(const Series &other) {
  for (const Curve &curve : other.curves) {
    int index = indexOf(curve.name);
    if (index < 0) {
      curves.append(Curve{curve.name, {}, curve.secondary, {}});
      index = curves.size() - 1;
    }
    curves[index].points += curve.points;
    if (!curve.location.isEmpty())
      curves[index].location = curve.location;
  }
}

void Series::cutAfter(double time) {
  for (Curve &curve : curves)
    curve.points.erase(std::remove_if(curve.points.begin(), curve.points.end(), [time](const QPointF &point) { return point.x() > time; }),
                       curve.points.end());
}

QStringList tokens(const QString &line) {
  QStringList list;
  QString current;
  int depth = 0;
  for (const QChar character : line) {
    if (character == QLatin1Char('('))
      ++depth;
    else if (character == QLatin1Char(')'))
      depth = std::max(0, depth - 1);
    if (depth == 0 && character.isSpace()) {
      if (!current.isEmpty())
        list << current;
      current.clear();
      continue;
    }
    current += character;
  }
  if (!current.isEmpty())
    list << current;
  return list;
}

namespace {

// The numbers of "(x y z)", or of each group of "((x y z) (x y z))"
QVector<QVector<double>> vectors(const QString &token) {
  QString inner = token.trimmed();
  inner = inner.mid(1, inner.size() - 2).trimmed();
  QVector<QVector<double>> groups;
  if (inner.contains(QLatin1Char('('))) {
    for (const QString &group : tokens(inner)) {
      const QVector<QVector<double>> nested = vectors(group);
      if (!nested.isEmpty())
        groups << nested.first();
    }
    return groups;
  }
  QVector<double> numbers;
  for (const QString &word : inner.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
    bool ok = false;
    const double number = word.toDouble(&ok);
    if (!ok)
      return {};
    numbers << number;
  }
  if (!numbers.isEmpty())
    groups << numbers;
  return groups;
}

// "forces(pressure viscous)" → forces, and pressure and viscous to name its groups
void splitGroupName(const QString &name, QString &base, QStringList &parts) {
  static const QRegularExpression kGroups(QStringLiteral(R"(^([^(]+)\((.+ .+)\)$)"));
  const QRegularExpressionMatch match = kGroups.match(name);
  if (match.hasMatch()) {
    base = match.captured(1);
    parts = match.captured(2).split(QLatin1Char(' '), Qt::SkipEmptyParts);
  } else {
    base = name;
    parts.clear();
  }
}

QString joined(const QStringList &words) { return words.join(QLatin1Char(' ')); }

} // namespace

QStringList directories(const QJsonObject &monitorSpec, const QString &item) {
  QStringList dirs;
  for (const QJsonValue &dir : monitorSpec.value(QStringLiteral("dirs")).toArray())
    dirs << QString(dir.toString()).replace(QStringLiteral("${item}"), item);
  return dirs.isEmpty() ? QStringList{item} : dirs;
}

Series parse(const QString &text, const QString &prefix, bool probes) {
  Series series;
  QStringList header;
  // "# Location 0 1": the columns after the time come in a group per location
  QStringList locations;
  for (const QString &raw : text.split(QLatin1Char('\n'))) {
    const QString line = raw.trimmed();
    if (line.isEmpty())
      continue;
    if (line.startsWith(QLatin1Char('#'))) {
      // "# Time  # Local  # Global": the column names, with stray #s
      QStringList names = tokens(line.mid(1));
      names.removeAll(QStringLiteral("#"));
      if (names.size() > 1 && names.first() == QLatin1String("Location")) {
        QStringList numbers = names.mid(1);
        bool all = true;
        for (const QString &number : numbers) {
          bool ok = false;
          number.toInt(&ok);
          all = all && ok;
        }
        if (all)
          locations = numbers;
      }
      if (!names.isEmpty() && names.first() == QLatin1String("Time")) {
        header = names;
        // Each location's columns named apart: hB hL hB hL → hB 0, hL 0, hB 1, hL 1
        const int columns = int(header.size()) - 1;
        if (!locations.isEmpty() && columns > 0 && columns % locations.size() == 0) {
          const int per = columns / int(locations.size());
          for (int i = 0; i < columns; ++i)
            header[i + 1] = header.at(i + 1) + QLatin1Char(' ') + locations.at(i / per);
        }
      }
      continue;
    }
    const QStringList cells = tokens(line);
    bool timeRead = false;
    const double time = cells.value(0).toDouble(&timeRead);
    if (!timeRead)
      continue;
    // The words of this row so far (its patch or field), and its last value's curve
    QStringList labels;
    int lastValue = -1;
    for (int i = 1; i < cells.size(); ++i) {
      const QString &cell = cells.at(i);
      QString column = header.value(i);
      if (column.isEmpty())
        column = QStringLiteral("column %1").arg(i);
      if (probes)
        column = QStringLiteral("probe ") + column;
      if (column == QLatin1String("cell") || column == QLatin1String("processor"))
        continue;
      QStringList nameWords;
      if (!prefix.isEmpty())
        nameWords << prefix;
      nameWords += labels;
      if (cell.startsWith(QLatin1Char('('))) {
        const QVector<QVector<double>> groups = vectors(cell);
        if (groups.isEmpty())
          continue;
        // A location belongs to the value before it
        if (column.startsWith(QLatin1String("location"))) {
          if (lastValue >= 0) {
            QStringList parts;
            for (const double component : groups.first())
              parts << QString::number(component, 'g', 4);
            series.curves[lastValue].location = QStringLiteral("(%1)").arg(parts.join(QLatin1Char(' ')));
          }
          continue;
        }
        QString base;
        QStringList groupNames;
        splitGroupName(column, base, groupNames);
        for (int g = 0; g < groups.size(); ++g) {
          const QVector<double> &vector = groups.at(g);
          const QString name = joined(nameWords + QStringList{groups.size() > 1 ? base : column}
                                      + (groups.size() > 1 ? QStringList{groupNames.value(g, QString::number(g + 1))} : QStringList{}));
          if (vector.size() == 1) {
            series.append(name, time, vector.first(), false);
            continue;
          }
          double square = 0;
          for (const double component : vector)
            square += component * component;
          series.append(name + QStringLiteral(" magnitude"), time, std::sqrt(square), false);
          static const char *kAxes[] = {"x", "y", "z"};
          for (int c = 0; c < vector.size(); ++c)
            series.append(name + QLatin1Char(' ') + (c < 3 ? QString::fromLatin1(kAxes[c]) : QString::number(c)), time, vector.at(c), true);
        }
        lastValue = series.indexOf(joined(nameWords + QStringList{column}) + QStringLiteral(" magnitude"));
        continue;
      }
      bool number = false;
      const double value = cell.toDouble(&number);
      if (!number) {
        // N/A and such are no value; any other word labels the row
        if (cell != QLatin1String("N/A"))
          labels << cell;
        continue;
      }
      const QString name = joined(nameWords + QStringList{column});
      series.append(name, time, value, false);
      lastValue = series.indexOf(name);
    }
  }
  return series;
}

Series parseLog(const QString &text, const QRegularExpression &pattern, const QStringList &curves) {
  // "Time = 0.00119048", Foundation's "Time = 0.00119048s"; not the banner's "Time   : 11:23"
  static const QRegularExpression kTime(QStringLiteral(R"(^Time = ([-+0-9.eE]+)s?\s*$)"));
  Series series;
  QVector<double> pending;
  for (const QString &raw : text.split(QLatin1Char('\n'))) {
    const QString line = raw.trimmed();
    if (const QRegularExpressionMatch time = kTime.match(line); time.hasMatch()) {
      bool ok = false;
      const double at = time.captured(1).toDouble(&ok);
      if (ok) {
        for (int i = 0; i < pending.size() && i < curves.size(); ++i)
          series.append(curves.at(i), at, pending.at(i), false);
      }
      pending.clear();
      continue;
    }
    if (const QRegularExpressionMatch match = pattern.match(line); match.hasMatch()) {
      pending.clear();
      for (int i = 1; i <= match.lastCapturedIndex(); ++i)
        pending << match.captured(i).toDouble();
    }
  }
  return series;
}

Series Reader::readLogs(const QString &caseDirectory, const QString &program, const QRegularExpression &pattern,
                        const QStringList &curves) {
  const QDir logs(QDir(caseDirectory).filePath(QStringLiteral("logs")));
  Series series;
  QSet<QString> seen;
  for (const QFileInfo &info : logs.entryInfoList({program + QStringLiteral("-*.log")}, QDir::Files, QDir::Name)) {
    const QString path = info.absoluteFilePath();
    seen.insert(path);
    File &file = m_files[path];
    if (file.size != info.size() || file.modified != info.lastModified()) {
      QFile reading(path);
      if (!reading.open(QIODevice::ReadOnly | QIODevice::Text))
        continue;
      file.series = parseLog(QString::fromUtf8(reading.readAll()), pattern, curves);
      file.size = info.size();
      file.modified = info.lastModified();
    }
    // A run's log without the lines (a -postProcess run) changes nothing
    if (file.series.isEmpty())
      continue;
    double first = std::numeric_limits<double>::infinity();
    for (const Curve &curve : file.series.curves) {
      if (!curve.points.isEmpty())
        first = std::min(first, curve.points.first().x());
    }
    // A run continued from an earlier time replaces what came after it
    for (Curve &curve : series.curves)
      curve.points.erase(std::remove_if(curve.points.begin(), curve.points.end(), [first](const QPointF &point) { return point.x() >= first; }),
                         curve.points.end());
    series.merge(file.series);
  }
  for (auto it = m_files.begin(); it != m_files.end();)
    it = seen.contains(it.key()) || !it.key().endsWith(QLatin1String(".log")) ? std::next(it) : m_files.erase(it);
  return series;
}

Series Reader::read(const QString &caseDirectory, const QStringList &dirs, double upTo, const QStringList &only) {
  const QDir postProcessing(QDir(caseDirectory).filePath(QStringLiteral("postProcessing")));
  // Every run of every directory, by its start
  struct Run {
    double start;
    QString path;
  };
  QVector<Run> runs;
  for (const QString &dir : dirs) {
    QDir directory(postProcessing.filePath(dir));
    // A function object of a region writes to postProcessing/<region>/<name> (a multi-region case)
    if (!directory.exists()) {
      for (const QString &region : postProcessing.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (QDir(postProcessing.filePath(region + QLatin1Char('/') + dir)).exists()) {
          directory.setPath(postProcessing.filePath(region + QLatin1Char('/') + dir));
          break;
        }
      }
    }
    for (const QString &name : directory.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
      bool number = false;
      const double start = name.toDouble(&number);
      if (number)
        runs.append(Run{start, directory.filePath(name)});
    }
  }
  std::stable_sort(runs.begin(), runs.end(), [](const Run &a, const Run &b) { return a.start < b.start; });

  Series series;
  QSet<QString> seen;
  for (const Run &run : runs) {
    const QDir directory(run.path);
    QFileInfoList files = directory.entryInfoList(QDir::Files, QDir::Name);
    if (!only.isEmpty())
      files.erase(std::remove_if(files.begin(), files.end(), [&only](const QFileInfo &file) { return !only.contains(file.fileName()); }),
                  files.end());
    // Curves of several .dat files are named by their file: force, moment; a restart's
    // file_<time>.dat is the same file
    static const QRegularExpression kRestart(QStringLiteral(R"(_[0-9.e+-]+$)"));
    QSet<QString> stems;
    for (const QFileInfo &file : files) {
      if (file.suffix() == QLatin1String("dat"))
        stems.insert(file.completeBaseName().remove(kRestart));
    }
    Series runSeries;
    for (const QFileInfo &info : files) {
      const QString path = info.absoluteFilePath();
      seen.insert(path);
      File &file = m_files[path];
      if (file.size != info.size() || file.modified != info.lastModified()) {
        QFile reading(path);
        if (!reading.open(QIODevice::ReadOnly | QIODevice::Text))
          continue;
        const bool dat = info.suffix() == QLatin1String("dat");
        // A probe's field file is named by the field, with no extension
        const bool probes = !dat && info.suffix().isEmpty();
        if (!dat && !probes)
          continue;
        const QString prefix = probes ? info.fileName() : (stems.size() > 1 ? info.completeBaseName().remove(kRestart) : QString());
        file.series = parse(QString::fromUtf8(reading.readAll()), prefix, probes);
        file.size = info.size();
        file.modified = info.lastModified();
      }
      runSeries.merge(file.series);
    }
    series.cutAfter(run.start);
    series.merge(runSeries);
  }
  series.cutAfter(upTo);
  // Forget files that went, such as a deleted postProcessing
  for (auto it = m_files.begin(); it != m_files.end();)
    it = seen.contains(it.key()) ? std::next(it) : m_files.erase(it);
  return series;
}

} // namespace MonitorFiles
