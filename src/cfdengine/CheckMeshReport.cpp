#include "CheckMeshReport.h"

#include <cmath>

#include <QRegularExpression>
#include <QVariantList>

namespace {

QString capture(const QString &log, const char *pattern) {
  const QRegularExpression expression(QString::fromLatin1(pattern),
                                       QRegularExpression::MultilineOption);
  return expression.match(log).captured(1);
}

// A number that may end a sentence, as in "Min volume = 1e-09."
double number(const QString &log, const char *pattern) {
  QString text = capture(log, pattern);
  while (text.endsWith(QLatin1Char('.')))
    text.chop(1);
  return text.toDouble();
}

QStringList marked(const QString &log, const char *pattern) {
  QStringList lines;
  const QRegularExpression expression(QString::fromLatin1(pattern), QRegularExpression::MultilineOption);
  for (auto it = expression.globalMatch(log); it.hasNext();)
    lines << it.next().captured(1).trimmed();
  return lines;
}

} // namespace

CheckMeshReport CheckMeshReport::parse(const QString &log) {
  CheckMeshReport report;
  report.points = capture(log, R"(^\s*points:\s+(\d+))").toLongLong();
  report.faces = capture(log, R"(^\s*faces:\s+(\d+))").toLongLong();
  report.cells = capture(log, R"(^\s*cells:\s+(\d+))").toLongLong();
  const QRegularExpression cellType(QStringLiteral(R"(^\s+(hexahedra|prisms|wedges|pyramids|tet wedges|tetrahedra|polyhedra):\s+(\d+))"),
                                    QRegularExpression::MultilineOption);
  for (auto it = cellType.globalMatch(log); it.hasNext();) {
    const QRegularExpressionMatch match = it.next();
    report.cellTypes.append({match.captured(1), match.captured(2).toLongLong()});
  }
  report.boundingBox = capture(log, R"(Overall domain bounding box (.*)$)").trimmed();
  report.geometricDirections = capture(log, R"(geometric \(non-empty/wedge\) directions (\([0-9 ]+\)))").trimmed();
  // "Max aspect ratio = 7.6 OK." passing, "Max aspect ratio: 1234, number of cells 5" failing
  report.maxAspectRatio = number(log, R"(ax aspect ratio(?: =|:)\s*([-+0-9.eE]+))");
  report.maxNonOrthogonality = number(log, R"(non-orthogonality Max: ([-+0-9.eE]+))");
  report.averageNonOrthogonality = number(log, R"(non-orthogonality Max: \S+ average: ([-+0-9.eE]+))");
  report.maxSkewness = number(log, R"(Max skewness = ([-+0-9.eE]+))");
  report.minVolume = number(log, R"(Min volume = ([-+0-9.eE]+))");
  report.totalVolume = number(log, R"(Total volume = ([-+0-9.eE]+))");
  report.failures = marked(log, R"(^\s*\*\*\*\s*(.+)$)");
  report.warnings = marked(log, R"(^\s*\*(?!\*)\s*(.+)$)");

  report.ok = log.contains(QRegularExpression(QStringLiteral("^Mesh OK\\.\\s*$"),
                                              QRegularExpression::MultilineOption));
  report.failedChecks = capture(log, R"(^\s*Failed (\d+) mesh checks?)").toInt();
  report.complete = report.ok || report.failedChecks > 0;
  return report;
}

QString CheckMeshReport::status(const QString &keyword) const {
  const auto mentions = [&keyword](const QStringList &lines) {
    for (const QString &line : lines) {
      if (line.contains(keyword, Qt::CaseInsensitive))
        return true;
    }
    return false;
  };
  return mentions(failures) ? QStringLiteral("failed") : mentions(warnings) ? QStringLiteral("warning") : QStringLiteral("ok");
}

QVariantMap CheckMeshReport::toVariantMap() const {
  QVariantList types;
  for (const auto &[name, count] : cellTypes)
    types.append(QVariantMap{{QStringLiteral("name"), name}, {QStringLiteral("count"), count}});
  // checkMesh's own limits, so the table can show how near each value is
  const auto check = [](const char *key, double value, const QString &limit, const QString &status) {
    return QVariantMap{{QStringLiteral("key"), QLatin1String(key)},
                       {QStringLiteral("value"), value},
                       {QStringLiteral("limit"), limit},
                       {QStringLiteral("status"), status}};
  };
  const QVariantList quality = {
      check("maxAspectRatio", maxAspectRatio, QStringLiteral("1000"), status(QStringLiteral("aspect ratio"))),
      check("maxNonOrthogonality", maxNonOrthogonality, QStringLiteral("70"), status(QStringLiteral("non-orthogonal"))),
      check("averageNonOrthogonality", averageNonOrthogonality, QString(), QStringLiteral("ok")),
      check("maxSkewness", maxSkewness, QStringLiteral("4"), status(QStringLiteral("skew"))),
      check("minVolume", minVolume, QStringLiteral("> 0"), status(QStringLiteral("volume")))};
  return {{QStringLiteral("complete"), complete},
          {QStringLiteral("ok"), ok},
          {QStringLiteral("failedChecks"), failedChecks},
          {QStringLiteral("points"), points},
          {QStringLiteral("faces"), faces},
          {QStringLiteral("cells"), cells},
          {QStringLiteral("cellTypes"), types},
          {QStringLiteral("boundingBox"), boundingBox},
          {QStringLiteral("maxAspectRatio"), maxAspectRatio},
          {QStringLiteral("maxNonOrthogonality"), maxNonOrthogonality},
          {QStringLiteral("averageNonOrthogonality"), averageNonOrthogonality},
          {QStringLiteral("maxSkewness"), maxSkewness},
          {QStringLiteral("totalVolume"), totalVolume},
          {QStringLiteral("quality"), quality},
          {QStringLiteral("failures"), failures},
          {QStringLiteral("warnings"), warnings}};
}

bool CheckMeshReport::bounds(std::array<double, 3> &low, std::array<double, 3> &high) const {
  static const QRegularExpression kNumber(QStringLiteral(R"([-+]?[0-9.]+(?:[eE][-+]?[0-9]+)?)"));
  QList<double> values;
  for (auto it = kNumber.globalMatch(boundingBox); it.hasNext();)
    values << it.next().captured(0).toDouble();
  if (values.size() != 6)
    return false;
  for (int i = 0; i < 3; ++i) {
    low[i] = values[i];
    high[i] = values[i + 3];
  }
  return true;
}

double CheckMeshReport::smallestCellSize() const {
  if (!(minVolume > 0))
    return 0;
  // A 2-D mesh is one cell deep in the direction it does not span: its cells' size is across
  // the other two
  const QStringList spans = QString(geometricDirections).remove(QLatin1Char('(')).remove(QLatin1Char(')')).split(QLatin1Char(' '), Qt::SkipEmptyParts);
  std::array<double, 3> low{}, high{};
  if (spans.size() == 3 && spans.count(QStringLiteral("0")) == 1 && bounds(low, high)) {
    const int flat = spans.indexOf(QStringLiteral("0"));
    const double depth = high[flat] - low[flat];
    if (depth > 0)
      return std::sqrt(minVolume / depth);
  }
  return std::cbrt(minVolume);
}
