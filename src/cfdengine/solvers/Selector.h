#ifndef SELECTOR_H
#define SELECTOR_H

#include "DictBuilder.h"

#include <QJsonObject>
#include <QString>

#include <array>

class IForkAdapter;

/**
 * Selector — a part of the mesh, as selectors.schema.json describes it: a box, sphere,
 * cylinder, the inside or outside of a surface of the project, a cell zone, or
 * everything. One type serves setFields initialization, topoSet zones, and, later,
 * snappyHexMesh's refinement regions (SnappySettings::regionSelector converts its box).
 */
// TODO: viewport gizmos to draw and drag a selector; snappyHexMesh's refinement regions as
// selectors (SnappySettings keeps its one box until meshing takes several).
namespace Selector {

QJsonObject box(const std::array<double, 3> &min, const std::array<double, 3> &max);
// Whether it is a box, and its corners
bool boxCorners(const QJsonObject &selector, std::array<double, 3> &min, std::array<double, 3> &max);
bool selectsEverything(const QJsonObject &selector);

// The topoSet cell source of a selector, such as boxToCell, with its entries written
// into coeffs; empty, with error set, for one it cannot write (everything has none)
QString writeCellSource(const QJsonObject &selector, const IForkAdapter &adapter, DictNode &coeffs, QString *error);

} // namespace Selector

#endif // !SELECTOR_H
