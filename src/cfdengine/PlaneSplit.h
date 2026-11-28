#ifndef PLANESPLIT_H
#define PLANESPLIT_H

#include <QString>
#include <QStringList>

#include <array>
#include <vector>

/**
 * Cutting geometry by a plane, for a model that is symmetric about it: the side the plane's
 * normal points to is kept, and the cut is closed by a cap, which a symmetry patch then
 * covers. splitStl works on an STL (here, Qt Core only); GeometryConverter::splitStep cuts a
 * STEP file with OpenCASCADE.
 */
namespace PlaneSplit {

using Point = std::array<double, 3>;
using Triangle = std::array<Point, 3>;

struct Plane {
  Point origin{0, 0, 0};
  // Need not be of unit length; the side it points to is kept
  Point normal{1, 0, 0};
};

// Whether a point is on the kept side (or on the plane)
bool keeps(const Plane &plane, const Point &point);
// The point's mirror image in the plane
Point mirrored(const Plane &plane, const Point &point);

struct Result {
  QString error;        // empty on success
  QStringList parts;    // the STL's solids, in order; the cap's last
  QString cap;          // the cap's solid, or empty when nothing was cut
  qint64 triangles = 0; // in the file written
  qint64 capTriangles = 0;
  QStringList warnings;
};

/**
 * Writes source's part on the kept side to target, an ASCII STL: each solid cut where the
 * plane crosses it, and, where the surface was closed, the cut closed by one more solid,
 * capName (made unique among the solids), triangulated across each loop of the cut with
 * its holes. Triangles lying in the plane are dropped, as the cap takes their place.
 * Refused when nothing, or everything, is on the kept side.
 */
Result splitStl(const QString &source, const QString &target, const Plane &plane, const QString &capName);

// Triangulates polygons in a plane, by ear clipping: loops of 2D points, outer boundaries
// counter-clockwise and holes clockwise, each hole inside an outer one. Returns triangles
// as indices into the loops' points, numbered in order across all loops, counter-clockwise.
std::vector<std::array<int, 3>> triangulateLoops(const std::vector<std::vector<std::array<double, 2>>> &loops);

} // namespace PlaneSplit

#endif // PLANESPLIT_H
