#ifndef SEEDSOURCE_H
#define SEEDSOURCE_H

#include "solvers/Selector.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QVariantMap>

#include <array>
#include <vector>

/**
 * SeedSource — where Postprocessing's streamlines start: a shape in the mesh, as JSON, and
 * the points spread over it, its arrows in the view, and what dragging one does.
 *
 *   line:      {type, p1, p2}: points from p1 to p2, ends included
 *   sphere:    {type, centre, radius}: points through its volume
 *   cylinder:  {type, p1, p2, radius}: points through its volume
 *   rectangle: {type, centre, normal ("x", "y", or "z"), width, height}: a grid of points on
 *              a rectangle across that axis; width along the first other axis (y for x,
 *              x for y and z), height along the second (z for x and y, y for z)
 *
 * Points are spread the same way every time (no random numbers), so the same source draws
 * the same streamlines at each time.
 */
namespace SeedSource {

using Point = Selector::Point;

QStringList types();
// A source of a type fitting a mesh of these bounds [xMin, xMax, yMin, yMax, zMin, zMax]:
// a line through its middle across its longest side, the other shapes 10% along that side
// from its low end, sized to the section; its numbers on round values
QJsonObject defaultSource(const QString &type, const std::array<double, 6> &bounds);
// What makes a source draw nothing: an unknown type, a point missing, a size of 0
QStringList problems(const QJsonObject &source);

// count points of the source (a rectangle's grid comes as close to count as it can)
std::vector<Point> points(const QJsonObject &source, int count);

// Its arrows, in a fixed order for each type, so a handle keeps its index while dragged:
//   line:      0-2 moving it, 3-5 moving p1 along x, y, z, 6-8 moving p2 along x, y, z
//   sphere:    as Selector's: 0-2 moving it, 3 its radius
//   cylinder:  as Selector's: 0-2 moving it, 3 its start, 4 its end, 5 its radius
//   rectangle: 0-2 moving it, 3 its width, 4 its height (about its centre)
QList<Selector::Handle> handles(const QJsonObject &source);
// The source after its handle moved distance along the handle's direction as it was when
// the drag began, landing on multiples of step (none with 0); sizes stay above 0
QJsonObject dragged(const QJsonObject &source, int handle, double distance, double step = 0);

// What VtkViewport::setRegionMarkers draws: the shape (a line, sphere, cylinder, or
// rectangle with its corners) and, with handles, its arrows; empty for a source with problems
QVariantMap scene(const QJsonObject &source, bool withHandles);

} // namespace SeedSource

#endif // !SEEDSOURCE_H
