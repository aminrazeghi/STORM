#ifndef CHECKMESHREPORT_H
#define CHECKMESHREPORT_H

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>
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
  // Each kind checkMesh counts, in its order, such as {"hexahedra", 8000}
  QList<QPair<QString, qint64>> cellTypes;
  QString boundingBox;
  double maxAspectRatio = 0;
  double maxNonOrthogonality = 0;
  double averageNonOrthogonality = 0;
  double maxSkewness = 0;
  double minVolume = 0;
  double totalVolume = 0;
  // What checkMesh marked "***", a failed check, and "*", a warning, without the marks
  QStringList failures;
  QStringList warnings;

  static CheckMeshReport parse(const QString &log);
  /** "ok", "warning", or "failed": what the log flagged with a word of keyword in it. */
  QString status(const QString &keyword) const;
  QVariantMap toVariantMap() const;
};

#endif // !CHECKMESHREPORT_H
