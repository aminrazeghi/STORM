#include "Caps.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

#include "pmp/algorithms/fairing.h"
#include "pmp/algorithms/hole_filling.h"
#include "pmp/surface_mesh.h"

namespace fluidx::mesh_detail {

namespace {
constexpr int kFairingPasses = 3;
constexpr double kPi = 3.14159265358979323846;

Point3 anyPerpendicular(const Point3& n) {
  const Point3 axis = std::fabs(n.x) < 0.9 ? Point3{1, 0, 0} : Point3{0, 1, 0};
  return normalized(cross(n, axis));
}

double cross2(const Point3& o, const Point3& a, const Point3& b, const Point3& u, const Point3& v) {
  // 2D cross product of (a-o) and (b-o) in the (u, v) plane.
  const double ax = dot(a - o, u), ay = dot(a - o, v);
  const double bx = dot(b - o, u), by = dot(b - o, v);
  return ax * by - ay * bx;
}
}  // namespace

bool triangulatePolygon(const std::vector<Point3>& polygon, const Point3& normal, std::vector<Tri>& tris) {
  const std::size_t n = polygon.size();
  if (n < 3) return false;
  const Point3 u = anyPerpendicular(normal);
  const Point3 v = cross(normal, u);  // u x v == normal

  std::vector<std::uint32_t> idx(n);
  for (std::size_t i = 0; i < n; ++i) idx[i] = static_cast<std::uint32_t>(i);

  // Ear clipping. Each ear must be strictly convex and contain no other polygon vertex.
  while (idx.size() > 3) {
    const std::size_t m = idx.size();
    bool clipped = false;
    for (std::size_t i = 0; i < m && !clipped; ++i) {
      const std::uint32_t prev = idx[(i + m - 1) % m];
      const std::uint32_t cur = idx[i];
      const std::uint32_t next = idx[(i + 1) % m];
      const Point3& A = polygon[prev];
      const Point3& B = polygon[cur];
      const Point3& C = polygon[next];
      if (cross2(A, B, C, u, v) <= 0.0) continue;  // reflex or degenerate

      bool contains = false;
      for (std::size_t k = 0; k < m && !contains; ++k) {
        const std::uint32_t w = idx[k];
        if (w == prev || w == cur || w == next) continue;
        const Point3& P = polygon[w];
        // P inside or on the boundary of triangle A-B-C (CCW): all three orientations >= 0.
        if (cross2(A, B, P, u, v) >= 0.0 && cross2(B, C, P, u, v) >= 0.0 && cross2(C, A, P, u, v) >= 0.0) {
          contains = true;
        }
      }
      if (contains) continue;

      tris.push_back({prev, cur, next});
      idx.erase(idx.begin() + static_cast<std::ptrdiff_t>(i));
      clipped = true;
    }
    if (!clipped) return false;
  }
  if (cross2(polygon[idx[0]], polygon[idx[1]], polygon[idx[2]], u, v) <= 0.0) return false;
  tris.push_back({idx[0], idx[1], idx[2]});
  return true;
}

bool planarCap(const std::vector<Point3>& rim, const Point3& normal, std::vector<Tri>& tris) {
  return triangulatePolygon(rim, normal, tris);
}

void discCap(const Point3& center, const Point3& normal, double radius, int segments,
             std::uint32_t baseIndex, std::vector<Point3>& newPoints, std::vector<Tri>& tris) {
  const Point3 u = anyPerpendicular(normal);
  const Point3 v = cross(normal, u);
  const std::uint32_t centerIdx = baseIndex;
  newPoints.push_back(center);
  for (int i = 0; i < segments; ++i) {
    const double a = 2.0 * kPi * i / segments;
    newPoints.push_back(center + (u * std::cos(a) + v * std::sin(a)) * radius);
  }
  for (int i = 0; i < segments; ++i) {
    const std::uint32_t p0 = baseIndex + 1 + static_cast<std::uint32_t>(i);
    const std::uint32_t p1 = baseIndex + 1 + static_cast<std::uint32_t>((i + 1) % segments);
    tris.push_back({centerIdx, p0, p1});  // CCW about normal
  }
}

namespace {

// Area-minimising relaxation of the cap's new vertices, with the rim held fixed.
// Liepa filling alone can bulge a cap well beyond the surface the rim lies on; PMP's
// minimize_area (cotangent-weighted implicit fairing, boundary locked) pulls it back
// towards a minimal surface spanning the rim. Runs on a cap-only mesh.
void minimizeCapArea(const std::vector<Point3>& points, FillResult& out, int passes) {
  const auto nPts = static_cast<std::uint32_t>(points.size());
  if (out.newPoints.empty() || out.tris.empty()) return;

  pmp::SurfaceMesh cap;
  std::unordered_map<std::uint32_t, pmp::IndexType> toLocal;
  auto local = [&](std::uint32_t g) -> pmp::IndexType {
    auto it = toLocal.find(g);
    if (it != toLocal.end()) return it->second;
    const Point3 p = g < nPts ? points[g] : out.newPoints[g - nPts];
    const auto idx = cap.add_vertex(pmp::Point(p.x, p.y, p.z)).idx();
    toLocal.emplace(g, idx);
    return idx;
  };
  for (const auto& t : out.tris) {
    const auto a = local(t[0]), b = local(t[1]), c = local(t[2]);
    cap.add_triangle(pmp::Vertex(a), pmp::Vertex(b), pmp::Vertex(c));
  }
  for (int i = 0; i < passes; ++i) pmp::minimize_area(cap);

  for (const auto& [g, l] : toLocal) {
    if (g < nPts) continue;
    const pmp::Point p = cap.position(pmp::Vertex(l));
    out.newPoints[g - nPts] = {p[0], p[1], p[2]};
  }
}

}  // namespace

FillResult fillHole(const std::vector<Point3>& points, const std::vector<Tri>& surface,
                    const std::vector<std::uint32_t>& loop) {
  FillResult out;
  const auto nPts = static_cast<std::uint32_t>(points.size());

  pmp::SurfaceMesh mesh;
  for (const auto& p : points) mesh.add_vertex(pmp::Point(p.x, p.y, p.z));
  for (const auto& t : surface) {
    mesh.add_triangle(pmp::Vertex(static_cast<pmp::IndexType>(t[0])),
                      pmp::Vertex(static_cast<pmp::IndexType>(t[1])),
                      pmp::Vertex(static_cast<pmp::IndexType>(t[2])));
  }
  const auto facesBefore = static_cast<std::size_t>(mesh.faces_size());

  const std::unordered_set<std::uint32_t> loopSet(loop.begin(), loop.end());
  pmp::Halfedge start;
  for (auto h : mesh.halfedges()) {
    if (mesh.is_boundary(h) && loopSet.count(static_cast<std::uint32_t>(mesh.from_vertex(h).idx()))) {
      start = h;
      break;
    }
  }
  if (!start.is_valid()) {
    out.error = "no boundary halfedge found for the opening loop";
    return out;
  }

  pmp::fill_hole(mesh, start);

  for (std::size_t f = facesBefore; f < static_cast<std::size_t>(mesh.faces_size()); ++f) {
    std::vector<std::uint32_t> ids;
    for (auto v : mesh.vertices(pmp::Face(static_cast<pmp::IndexType>(f)))) {
      ids.push_back(static_cast<std::uint32_t>(v.idx()));
    }
    if (ids.size() != 3) {
      out.error = "hole filling produced a non-triangular face";
      return out;
    }
    out.tris.push_back({ids[0], ids[1], ids[2]});
  }

  // Map pmp vertex indices: existing ones keep their index, new ones are appended.
  const auto nVerts = static_cast<std::uint32_t>(mesh.vertices_size());
  for (std::uint32_t i = nPts; i < nVerts; ++i) {
    const pmp::Point p = mesh.position(pmp::Vertex(static_cast<pmp::IndexType>(i)));
    out.newPoints.push_back({p[0], p[1], p[2]});
  }
  minimizeCapArea(points, out, kFairingPasses);
  out.ok = !out.tris.empty();
  if (!out.ok) out.error = "hole filling produced no faces";
  return out;
}

}  // namespace fluidx::mesh_detail
