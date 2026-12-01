#ifndef MESHREGIONREPORT_H
#define MESHREGIONREPORT_H

#include "CaseModel.h"

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

#include <functional>

/**
 * MeshRegionReport — what a multi-region mesh came out as, from snappyHexMesh's and
 * splitMeshRegions' logs (v2606's, heatTransfer/chtMultiRegionFoam/snappyMultiRegionHeater):
 * each region's cells, the interfaces between regions with their patches
 * (<a>_to_<b>, mappedWall), and what went wrong: cells in no region (a part reached from
 * no named point, which splitMeshRegions calls domain<N>), regions asked for that have no
 * cells, two points in the same part (snappyHexMesh only warns, and one zone stays
 * empty), and parts no point reached, which snappyHexMesh removes.
 */
struct MeshRegionReport {
  struct Region {
    QString name;
    QString type; // fluid or solid, as asked; empty for one that was not
    int cells = 0;
    bool assigned = true; // in a cellZone, so a region of its own
  };
  struct Interface {
    QString first;
    QString second;
    int faces = 0;
    QStringList patches; // first_to_second and second_to_first
  };
  struct Issue {
    QString severity; // "error", "warning", or "info"
    QString message;
  };

  bool complete = false;
  QVector<Region> regions;
  QVector<Interface> interfaces;
  int totalCells = 0;
  int unassignedCells = 0;
  // The parts snappyHexMesh's castellated mesh had, and those a point was in
  int parts = 0;
  int reachedParts = 0;
  QList<QStringList> sharedParts; // regions whose points are in one part
  QStringList emptyRegions;       // asked for, without cells
  QStringList missingRegions;     // split, but no mesh in constant/<name>
  QList<Issue> issues;

  // snappyHexMesh's "For cellZone <zone> found point (...) in global region <n> out of <m>
  // regions.": each zone's part, and the parts there were (into *parts)
  static QMap<QString, int> pointParts(const QString &snappyLog, int *parts);
  // The report of the two logs, for the regions asked for; regionMeshExists says whether
  // a region's mesh was written (constant/<name>/polyMesh)
  static MeshRegionReport parse(const QString &snappyLog, const QString &splitLog, const QVector<MeshRegion> &asked,
                                const std::function<bool(const QString &)> &regionMeshExists = {});

  QVariantMap toVariantMap() const;
};

#endif // !MESHREGIONREPORT_H
