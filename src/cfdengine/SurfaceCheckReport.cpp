#include "SurfaceCheckReport.h"

#include <QRegularExpression>

SurfaceCheckReport SurfaceCheckReport::parse(const QString &log) {
  SurfaceCheckReport report;
  const auto capture = [&log](const char *pattern) {
    return QRegularExpression(QString::fromLatin1(pattern), QRegularExpression::MultilineOption).match(log).captured(1);
  };
  report.triangles = capture(R"(^Triangles\s*:\s*(\d+))").toLongLong();
  report.boundingBox = capture(R"(^Bounding Box\s*:\s*(.*)$)").trimmed();
  report.closed = log.contains(QStringLiteral("Surface is closed."));
  report.openEdges = capture(R"(Surface is not closed since not all edges \((\d+)\))").toLongLong();
  report.complete = report.closed || log.contains(QStringLiteral("Surface is not closed"));
  report.illegalTriangles = log.contains(QStringLiteral("Surface has ")) &&
                            !log.contains(QStringLiteral("Surface has no illegal triangles"));
  return report;
}

QVariantMap SurfaceCheckReport::toVariantMap() const {
  return {{QStringLiteral("complete"), complete},
          {QStringLiteral("closed"), closed},
          {QStringLiteral("triangles"), triangles},
          {QStringLiteral("openEdges"), openEdges},
          {QStringLiteral("illegalTriangles"), illegalTriangles},
          {QStringLiteral("boundingBox"), boundingBox}};
}
