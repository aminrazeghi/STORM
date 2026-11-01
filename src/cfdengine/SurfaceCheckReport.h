#ifndef SURFACECHECKREPORT_H
#define SURFACECHECKREPORT_H

#include <QString>
#include <QVariantMap>

/**
 * SurfaceCheckReport — the important diagnostics in surfaceCheck's output, which
 * exits 0 whatever it finds in the surface.
 */
struct SurfaceCheckReport {
  bool complete = false; // surfaceCheck said whether the surface is closed
  bool closed = false;
  qint64 triangles = 0;
  qint64 openEdges = 0;
  bool illegalTriangles = false;
  QString boundingBox;

  static SurfaceCheckReport parse(const QString &log);
  QVariantMap toVariantMap() const;
};

#endif // !SURFACECHECKREPORT_H
