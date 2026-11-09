#ifndef CASELAYOUTS_H
#define CASELAYOUTS_H

#include "ICaseLayout.h"

/** One region: the region is ignored, so files keep OpenFOAM's usual paths. */
class SingleRegionLayout : public ICaseLayout {
public:
  QString pathFor(const QString &file, const QString &region = {}) const override;
  bool multiRegion() const override { return false; }
};

/** Regions side by side, as splitMeshRegions leaves them: a region's file goes in a
 *  directory of its name inside 0/, constant/, or system/. */
class MultiRegionLayout : public ICaseLayout {
public:
  QString pathFor(const QString &file, const QString &region = {}) const override;
  bool multiRegion() const override { return true; }
};

#endif // !CASELAYOUTS_H
