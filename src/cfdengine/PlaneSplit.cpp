#include "PlaneSplit.h"

#include "GeometryConverter.h"
#include "StlFile.h"

#include <QFile>
#include <QObject>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <set>

namespace GeometryConverter::detail {
bool writeStl(const QString &path, const QStringList &names,
              const std::vector<std::vector<std::array<std::array<double, 3>, 3>>> &parts, QString &error);
}

namespace PlaneSplit {

namespace {

using Point2 = std::array<double, 2>;

double dot(const Point &a, const Point &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Point sub(const Point &a, const Point &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Point cross(const Point &a, const Point &b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
Point unit(const Point &a) {
  const double length = std::sqrt(dot(a, a));
  return length > 0 ? Point{a[0] / length, a[1] / length, a[2] / length} : Point{1, 0, 0};
}

// An STL's solids, each block of a name joined to the first of that name
struct Solid {
  QString name;
  std::vector<Triangle> triangles;
};

bool readSolids(const QString &path, std::vector<Solid> &solids, QString &error) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    error = QObject::tr("Cannot read %1: %2").arg(path, file.errorString());
    return false;
  }
  const QByteArray contents = file.readAll();
  if (isBinaryStl(path)) {
    Solid solid{kUnnamedStlPart, {}};
    for (qint64 at = 84; at + 50 <= contents.size(); at += 50) {
      float values[12];
      std::memcpy(values, contents.constData() + at, sizeof(values));
      solid.triangles.push_back({Point{values[3], values[4], values[5]}, Point{values[6], values[7], values[8]},
                                 Point{values[9], values[10], values[11]}});
    }
    solids.push_back(std::move(solid));
    return true;
  }
  Solid *current = nullptr;
  std::vector<Point> corners;
  for (const QByteArray &raw : contents.split('\n')) {
    const QByteArray line = raw.simplified();
    if (line.startsWith("solid")) {
      QString name = QString::fromUtf8(line.mid(5)).trimmed();
      if (name.isEmpty())
        name = kUnnamedStlPart;
      const auto found = std::find_if(solids.begin(), solids.end(), [&](const Solid &s) { return s.name == name; });
      if (found != solids.end()) {
        current = &*found;
      } else {
        solids.push_back(Solid{name, {}});
        current = &solids.back();
      }
      corners.clear();
    } else if (line.startsWith("vertex ")) {
      const QList<QByteArray> words = line.split(' ');
      if (words.size() == 4)
        corners.push_back({words[1].toDouble(), words[2].toDouble(), words[3].toDouble()});
    } else if (line.startsWith("endloop")) {
      if (corners.size() == 3) {
        if (!current) {
          solids.push_back(Solid{kUnnamedStlPart, {}});
          current = &solids.back();
        }
        current->triangles.push_back({corners[0], corners[1], corners[2]});
      }
      corners.clear();
    }
  }
  return true;
}

double cross2(const Point2 &o, const Point2 &a, const Point2 &b) {
  return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
}

double signedArea(const std::vector<Point2> &loop) {
  double area = 0;
  for (size_t i = 0; i < loop.size(); ++i) {
    const Point2 &a = loop[i];
    const Point2 &b = loop[(i + 1) % loop.size()];
    area += a[0] * b[1] - b[0] * a[1];
  }
  return area / 2;
}

bool insideLoop(const std::vector<Point2> &loop, const Point2 &p) {
  bool inside = false;
  for (size_t i = 0, j = loop.size() - 1; i < loop.size(); j = i++) {
    const Point2 &a = loop[i];
    const Point2 &b = loop[j];
    if ((a[1] > p[1]) != (b[1] > p[1]) && p[0] < (b[0] - a[0]) * (p[1] - a[1]) / (b[1] - a[1]) + a[0])
      inside = !inside;
  }
  return inside;
}

// p in the triangle abc (counter-clockwise), its edges included
bool inTriangle(const Point2 &p, const Point2 &a, const Point2 &b, const Point2 &c, double tolerance) {
  return cross2(a, b, p) >= -tolerance && cross2(b, c, p) >= -tolerance && cross2(c, a, p) >= -tolerance;
}

} // namespace

bool keeps(const Plane &plane, const Point &point) { return dot(sub(point, plane.origin), plane.normal) >= 0; }

Point mirrored(const Plane &plane, const Point &point) {
  const Point n = unit(plane.normal);
  const double d = dot(sub(point, plane.origin), n);
  return {point[0] - 2 * d * n[0], point[1] - 2 * d * n[1], point[2] - 2 * d * n[2]};
}

std::vector<std::array<int, 3>> triangulateLoops(const std::vector<std::vector<Point2>> &loops) {
  std::vector<Point2> points;
  std::vector<std::vector<int>> indices;
  for (const auto &loop : loops) {
    std::vector<int> ids;
    for (const Point2 &p : loop) {
      ids.push_back(int(points.size()));
      points.push_back(p);
    }
    indices.push_back(ids);
  }
  double extent = 0;
  for (const Point2 &p : points)
    extent = std::max({extent, std::abs(p[0]), std::abs(p[1])});
  const double tolerance = 1e-12 * std::max(extent * extent, 1e-300);

  // Each hole goes with the smallest outer boundary around it
  std::vector<double> areas;
  for (const auto &loop : loops)
    areas.push_back(signedArea(loop));
  std::vector<std::vector<size_t>> holesOf(loops.size());
  for (size_t h = 0; h < loops.size(); ++h) {
    if (areas[h] >= 0 || loops[h].empty())
      continue;
    long best = -1;
    for (size_t o = 0; o < loops.size(); ++o) {
      if (areas[o] > 0 && insideLoop(loops[o], loops[h][0]) && (best < 0 || areas[o] < areas[size_t(best)]))
        best = long(o);
    }
    if (best >= 0)
      holesOf[size_t(best)].push_back(h);
  }

  std::vector<std::array<int, 3>> triangles;
  for (size_t o = 0; o < loops.size(); ++o) {
    if (areas[o] <= 0 || loops[o].size() < 3)
      continue;
    std::vector<int> polygon = indices[o];
    // Holes joined to the boundary by a bridge, rightmost first (Eberly's method)
    std::vector<size_t> holes = holesOf[o];
    const auto rightmost = [&](size_t h) {
      size_t at = 0;
      for (size_t i = 1; i < indices[h].size(); ++i) {
        if (points[size_t(indices[h][i])][0] > points[size_t(indices[h][at])][0])
          at = i;
      }
      return at;
    };
    std::sort(holes.begin(), holes.end(), [&](size_t a, size_t b) {
      return points[size_t(indices[a][rightmost(a)])][0] > points[size_t(indices[b][rightmost(b)])][0];
    });
    for (size_t h : holes) {
      const size_t mAt = rightmost(h);
      const Point2 m = points[size_t(indices[h][mAt])];
      // The nearest crossing of the ray from m along +x with the polygon's edges
      double nearest = std::numeric_limits<double>::max();
      long edge = -1;
      for (size_t i = 0; i < polygon.size(); ++i) {
        const Point2 &a = points[size_t(polygon[i])];
        const Point2 &b = points[size_t(polygon[(i + 1) % polygon.size()])];
        if ((a[1] > m[1]) == (b[1] > m[1]))
          continue;
        const double x = a[0] + (m[1] - a[1]) * (b[0] - a[0]) / (b[1] - a[1]);
        if (x >= m[0] && x < nearest) {
          nearest = x;
          edge = long(i);
        }
      }
      if (edge < 0)
        continue;
      const size_t ia = size_t(edge), ib = (size_t(edge) + 1) % polygon.size();
      size_t visible = points[size_t(polygon[ia])][0] > points[size_t(polygon[ib])][0] ? ia : ib;
      const Point2 hit{nearest, m[1]};
      const Point2 candidate = points[size_t(polygon[visible])];
      // A reflex vertex inside (m, hit, candidate) blocks the view: take the one nearest the ray
      double bestAngle = std::numeric_limits<double>::max();
      for (size_t i = 0; i < polygon.size(); ++i) {
        if (i == visible)
          continue;
        const Point2 &p = points[size_t(polygon[i])];
        const Point2 &prev = points[size_t(polygon[(i + polygon.size() - 1) % polygon.size()])];
        const Point2 &next = points[size_t(polygon[(i + 1) % polygon.size()])];
        if (cross2(prev, p, next) > 0)
          continue;
        const bool inside = cross2(m, hit, candidate) >= 0 ? inTriangle(p, m, hit, candidate, 0)
                                                            : inTriangle(p, m, candidate, hit, 0);
        if (!inside || p[0] < m[0])
          continue;
        const double angle = std::atan2(std::abs(p[1] - m[1]), p[0] - m[0]);
        if (angle < bestAngle) {
          bestAngle = angle;
          visible = i;
        }
      }
      std::vector<int> merged(polygon.begin(), polygon.begin() + long(visible) + 1);
      const auto &hole = indices[h];
      for (size_t k = 0; k <= hole.size(); ++k)
        merged.push_back(hole[(mAt + k) % hole.size()]);
      merged.insert(merged.end(), polygon.begin() + long(visible), polygon.end());
      polygon = std::move(merged);
    }

    // Ear clipping
    std::vector<int> left = polygon;
    size_t guard = 0;
    while (left.size() > 3 && guard < 4 * polygon.size() * polygon.size() + 16) {
      bool clipped = false;
      for (size_t i = 0; i < left.size() && !clipped; ++i) {
        ++guard;
        const int ip = left[(i + left.size() - 1) % left.size()], ic = left[i], in = left[(i + 1) % left.size()];
        const Point2 &a = points[size_t(ip)], &b = points[size_t(ic)], &c = points[size_t(in)];
        if (cross2(a, b, c) <= tolerance)
          continue;
        bool blocked = false;
        for (const int other : left) {
          const Point2 &p = points[size_t(other)];
          if (other == ip || other == ic || other == in || p == a || p == b || p == c)
            continue;
          if (inTriangle(p, a, b, c, tolerance)) {
            blocked = true;
            break;
          }
        }
        if (blocked)
          continue;
        triangles.push_back({ip, ic, in});
        left.erase(left.begin() + long(i));
        clipped = true;
      }
      if (!clipped) {
        // Only degenerate corners are left: clip the flattest convex one, or any
        size_t pick = 0;
        double best = -std::numeric_limits<double>::max();
        for (size_t i = 0; i < left.size(); ++i) {
          const double turn = cross2(points[size_t(left[(i + left.size() - 1) % left.size()])], points[size_t(left[i])],
                                     points[size_t(left[(i + 1) % left.size()])]);
          if (turn > best) {
            best = turn;
            pick = i;
          }
        }
        if (best > tolerance)
          triangles.push_back({left[(pick + left.size() - 1) % left.size()], left[pick], left[(pick + 1) % left.size()]});
        left.erase(left.begin() + long(pick));
      }
    }
    if (left.size() == 3 && cross2(points[size_t(left[0])], points[size_t(left[1])], points[size_t(left[2])]) > tolerance)
      triangles.push_back({left[0], left[1], left[2]});
  }
  return triangles;
}

Result splitStl(const QString &source, const QString &target, const Plane &plane, const QString &capName) {
  Result result;
  std::vector<Solid> solids;
  if (!readSolids(source, solids, result.error))
    return result;
  const Point n = unit(plane.normal);
  Point low{1e300, 1e300, 1e300}, high{-1e300, -1e300, -1e300};
  for (const Solid &solid : solids) {
    for (const Triangle &t : solid.triangles) {
      for (const Point &p : t) {
        for (int k = 0; k < 3; ++k) {
          low[size_t(k)] = std::min(low[size_t(k)], p[size_t(k)]);
          high[size_t(k)] = std::max(high[size_t(k)], p[size_t(k)]);
        }
      }
    }
  }
  if (low[0] > high[0]) {
    result.error = QObject::tr("The STL has no triangles.");
    return result;
  }
  const double diagonal = std::sqrt(dot(sub(high, low), sub(high, low)));
  const double eps = 1e-9 * std::max(diagonal, 1e-300);
  const auto distance = [&](const Point &p) { return dot(sub(p, plane.origin), n); };
  const auto sign = [&](double d) { return d > eps ? 1 : d < -eps ? -1 : 0; };
  // Where the plane crosses an edge, the same whichever triangle asks
  const auto crossing = [&](Point a, Point b) {
    if (b < a)
      std::swap(a, b);
    const double da = distance(a), db = distance(b);
    const double t = da / (da - db);
    return Point{a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), a[2] + t * (b[2] - a[2])};
  };

  std::vector<std::vector<Triangle>> kept(solids.size());
  qint64 removed = 0;
  qint64 total = 0;
  for (size_t s = 0; s < solids.size(); ++s) {
    for (const Triangle &t : solids[s].triangles) {
      ++total;
      const std::array<double, 3> d{distance(t[0]), distance(t[1]), distance(t[2])};
      const std::array<int, 3> side{sign(d[0]), sign(d[1]), sign(d[2])};
      const bool anyBelow = side[0] < 0 || side[1] < 0 || side[2] < 0;
      const bool anyAbove = side[0] > 0 || side[1] > 0 || side[2] > 0;
      if (!anyBelow && !anyAbove) {
        ++removed; // in the plane: the cap stands in for it
        continue;
      }
      if (!anyBelow) {
        kept[s].push_back(t);
        continue;
      }
      if (!anyAbove) {
        ++removed;
        continue;
      }
      // The part above the plane, as a polygon of 3 or 4 corners in the same turn
      std::vector<Point> polygon;
      for (int i = 0; i < 3; ++i) {
        const int j = (i + 1) % 3;
        if (side[size_t(i)] >= 0)
          polygon.push_back(t[size_t(i)]);
        if (side[size_t(i)] * side[size_t(j)] < 0)
          polygon.push_back(crossing(t[size_t(i)], t[size_t(j)]));
      }
      for (size_t k = 1; k + 1 < polygon.size(); ++k)
        kept[s].push_back({polygon[0], polygon[k], polygon[k + 1]});
    }
  }
  qint64 keptCount = 0;
  for (const auto &part : kept)
    keptCount += qint64(part.size());
  if (keptCount == 0) {
    result.error = QObject::tr("Nothing of the geometry is on the side the arrow points to. Flip the plane, or move it.");
    return result;
  }
  if (removed == 0 && keptCount == total) {
    result.error = QObject::tr("The plane does not cut the geometry: all of it is on the kept side. Move the plane onto it.");
    return result;
  }

  // The cut: edges of what is kept that lie in the plane and that no kept triangle shares
  std::map<Point, int> ids;
  std::vector<Point> vertices;
  const auto idOf = [&](const Point &p) {
    const auto found = ids.find(p);
    if (found != ids.end())
      return found->second;
    ids.emplace(p, int(vertices.size()));
    vertices.push_back(p);
    return int(vertices.size()) - 1;
  };
  std::multiset<std::pair<int, int>> edges;
  std::vector<std::pair<int, int>> onPlane;
  for (const auto &part : kept) {
    for (const Triangle &t : part) {
      for (int i = 0; i < 3; ++i) {
        const Point &a = t[size_t(i)], &b = t[size_t((i + 1) % 3)];
        const int ia = idOf(a), ib = idOf(b);
        edges.insert({ia, ib});
        if (std::abs(distance(a)) <= eps && std::abs(distance(b)) <= eps && ia != ib)
          onPlane.push_back({ia, ib});
      }
    }
  }
  // Each open edge, turned around, is an edge of the cap
  std::multimap<int, int> next;
  for (const auto &[a, b] : onPlane) {
    if (edges.count({b, a}) < edges.count({a, b}))
      next.insert({b, a});
  }
  std::vector<std::vector<int>> loops;
  bool open = false;
  while (!next.empty()) {
    auto start = next.begin();
    std::vector<int> loop{start->first};
    int at = start->second;
    next.erase(start);
    while (at != loop.front()) {
      const auto found = next.find(at);
      if (found == next.end()) {
        open = true;
        break;
      }
      loop.push_back(at);
      at = found->second;
      next.erase(found);
    }
    if (at == loop.front() && loop.size() >= 3)
      loops.push_back(loop);
  }
  if (open)
    result.warnings << QObject::tr("The STL is not closed where the plane cuts it, so part of the cut is left open.");

  QStringList names;
  std::vector<std::vector<Triangle>> parts;
  for (size_t s = 0; s < solids.size(); ++s) {
    if (kept[s].empty())
      continue;
    names << solids[s].name;
    parts.push_back(kept[s]);
    result.triangles += qint64(kept[s].size());
  }

  if (!loops.empty()) {
    // The cap faces away from what is kept: counter-clockwise seen from -n
    const Point w{-n[0], -n[1], -n[2]};
    const Point helper = std::abs(w[0]) < 0.9 ? Point{1, 0, 0} : Point{0, 1, 0};
    const Point u = unit(cross(helper, w));
    const Point v = cross(w, u);
    std::vector<std::vector<Point2>> flat;
    std::vector<int> order;
    for (const auto &loop : loops) {
      std::vector<Point2> points;
      for (int id : loop) {
        const Point p = sub(vertices[size_t(id)], plane.origin);
        points.push_back({dot(p, u), dot(p, v)});
      }
      flat.push_back(points);
    }
    // An STL turned inside out gives the loops the other way round: mirror the view of them
    size_t largest = 0;
    for (size_t i = 1; i < flat.size(); ++i) {
      if (std::abs(signedArea(flat[i])) > std::abs(signedArea(flat[largest])))
        largest = i;
    }
    if (signedArea(flat[largest]) < 0) {
      for (auto &loop : flat) {
        for (auto &p : loop)
          p[1] = -p[1];
      }
      result.warnings << QObject::tr("The STL's triangles face inwards; the cap faces the same way.");
    }
    for (const auto &loop : loops)
      order.insert(order.end(), loop.begin(), loop.end());
    const auto capTriangles = triangulateLoops(flat);
    std::vector<Triangle> cap;
    for (const auto &t : capTriangles)
      cap.push_back({vertices[size_t(order[size_t(t[0])])], vertices[size_t(order[size_t(t[1])])],
                     vertices[size_t(order[size_t(t[2])])]});
    if (!cap.empty()) {
      QStringList taken = names;
      result.cap = GeometryConverter::partName(capName, taken, QStringLiteral("symmetry"));
      names << result.cap;
      parts.push_back(cap);
      result.capTriangles = qint64(cap.size());
      result.triangles += result.capTriangles;
    }
  }
  if (!GeometryConverter::detail::writeStl(target, names, parts, result.error))
    return result;
  result.parts = names;
  return result;
}

} // namespace PlaneSplit
