#ifndef CHECKMESHREPORT_H
#define CHECKMESHREPORT_H

#include <QString>
#include <QVariantMap>

/**
 * CheckMeshReport — the important diagnostics in checkMesh's output. A passing
 * report describes mesh quality only, not the quality of a solution.
 */
struct CheckMeshReport {
  bool complete = false; // checkMesh reached its verdict
  bool ok = false;       // "Mesh OK."
  int failedChecks = 0;  // "Failed N mesh checks."
  qint64 points = 0;
  qint64 faces = 0;
  qint64 cells = 0;
  QString boundingBox;
  double maxAspectRatio = 0;
  double maxNonOrthogonality = 0;
  double averageNonOrthogonality = 0;
  double maxSkewness = 0;

  static CheckMeshReport parse(const QString &log);
  QVariantMap toVariantMap() const;
};

#endif // !CHECKMESHREPORT_H
