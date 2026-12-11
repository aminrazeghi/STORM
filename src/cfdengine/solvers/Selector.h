#ifndef SELECTOR_H
#define SELECTOR_H

#include "DictBuilder.h"

#include <QJsonObject>
#include <QString>

#include <array>

class IForkAdapter;

/**
 * Selector — a part of the mesh, as selectors.schema.json describes it: a box, sphere,
 * cylinder, the inside or outside of a surface of the project, everything below a level
 * (a plane with its normal up), a cell zone, or everything. One type serves setFields initialization, topoSet zones, and, later,
 * snappyHexMesh's refinement regions (SnappySettings::regionSelector converts its box).
 */
// TODO: snappyHexMesh's refinement regions as selectors (SnappySettings keeps its one box
// until meshing takes several).
namespace Selector {

using Point = std::array<double, 3>;

QJsonObject box(const std::array<double, 3> &min, const std::array<double, 3> &max);
// Whether it is a box, and its corners
bool boxCorners(const QJsonObject &selector, std::array<double, 3> &min, std::array<double, 3> &max);
bool selectsEverything(const QJsonObject &selector);
// What makes a selector of a valid shape select nothing, or what OpenFOAM refuses: a box
// with a min not below its max, a radius of 0, a cylinder of no length, a surface whose
// name is not a file name OpenFOAM reads. The schema's own errors are not repeated.
QStringList problems(const QJsonObject &selector);
// The project STL a surface selector names, or empty
QString surfaceName(const QJsonObject &selector);

// A surface selector may move and scale its STL: each point p of the file becomes
// centre + scale (p - centre) + translate, centre being the middle of the file's bounding
// box. Unmoved, it has neither key.
double surfaceScale(const QJsonObject &selector);
Point surfaceTranslate(const QJsonObject &selector);
bool surfaceMoved(const QJsonObject &selector);
// The name of the case's copy of a surface selector's STL: the STL's, or for a moved one
// the STL's with a suffix of its placement, so two placements of one STL are two files
QString surfaceCopyName(const QJsonObject &selector);

// What the viewport drags to move or resize a selector: an arrow from origin along
// direction (a unit vector). role is "move", "resize", or "point" (a surface's outside
// point). For a surface, frameCentre and frameHalfDiagonal are the STL file's bounding
// box's middle and half its diagonal, unmoved.
struct Handle {
  Point origin{};
  Point direction{};
  QString role;
};
// In a fixed order for each type, so a handle keeps its index while dragged:
//   box:      0-5 its sides (x min, x max, y min, ...), 6-8 moving it along x, y, z
//   sphere:   0-2 moving it, 3 its radius
//   cylinder: 0-2 moving it, 3 its start, 4 its end (along its axis), 5 its radius
//   surface:  0-2 moving it, 3 its scale, 4-6 moving its outside point
//   level:    0 raising or lowering it along its normal
QList<Handle> handles(const QJsonObject &selector, const Point &frameCentre = {}, double frameHalfDiagonal = 0);
// The selector after its handle has moved distance along the handle's direction as it was
// when the drag began; sizes stay above 0, and a box's min below its max. With a step,
// what the drag changes lands on a multiple of it (a surface's scale on hundredths), and
// moving keeps the size.
QJsonObject dragged(const QJsonObject &selector, int handle, double distance, const Point &frameCentre = {},
                    double frameHalfDiagonal = 0, double step = 0);

// The topoSet cell source of a selector, such as boxToCell, with its entries written
// into coeffs; empty, with error set, for one it cannot write (everything has none)
QString writeCellSource(const QJsonObject &selector, const IForkAdapter &adapter, DictNode &coeffs, QString *error);

} // namespace Selector

#endif // !SELECTOR_H
