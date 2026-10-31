#include "CheckMeshReport.h"

#include <QRegularExpression>

namespace {

QString capture(const QString &log, const char *pattern) {
  const QRegularExpression expression(QString::fromLatin1(pattern),
                                       QRegularExpression::MultilineOption);
  return expression.match(log).captured(1);
}

} // namespace

CheckMeshReport CheckMeshReport::parse(const QString &log) {
  CheckMeshReport report;
  report.points = capture(log, R"(^\s*points:\s+(\d+))").toLongLong();
  report.faces = capture(log, R"(^\s*faces:\s+(\d+))").toLongLong();
  report.cells = capture(log, R"(^\s*cells:\s+(\d+))").toLongLong();
  report.boundingBox = capture(log, R"(Overall domain bounding box (.*)$)").trimmed();
  report.maxAspectRatio = capture(log, R"(Max aspect ratio = (\S+))").toDouble();
  report.maxNonOrthogonality = capture(log, R"(non-orthogonality Max: (\S+))").toDouble();
  report.averageNonOrthogonality = capture(log, R"(non-orthogonality Max: \S+ average: (\S+))").toDouble();
  report.maxSkewness = capture(log, R"(Max skewness = (\S+))").toDouble();

  report.ok = log.contains(QRegularExpression(QStringLiteral("^Mesh OK\\.\\s*$"),
                                              QRegularExpression::MultilineOption));
  report.failedChecks = capture(log, R"(^\s*Failed (\d+) mesh checks?)").toInt();
  report.complete = report.ok || report.failedChecks > 0;
  return report;
}

QVariantMap CheckMeshReport::toVariantMap() const {
  return {{QStringLiteral("complete"), complete},
          {QStringLiteral("ok"), ok},
          {QStringLiteral("failedChecks"), failedChecks},
          {QStringLiteral("points"), points},
          {QStringLiteral("faces"), faces},
          {QStringLiteral("cells"), cells},
          {QStringLiteral("boundingBox"), boundingBox},
          {QStringLiteral("maxAspectRatio"), maxAspectRatio},
          {QStringLiteral("maxNonOrthogonality"), maxNonOrthogonality},
          {QStringLiteral("averageNonOrthogonality"), averageNonOrthogonality},
          {QStringLiteral("maxSkewness"), maxSkewness}};
}
