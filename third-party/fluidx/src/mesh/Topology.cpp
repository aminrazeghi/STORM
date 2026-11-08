#include "Topology.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <queue>

namespace fluidx::mesh_detail {

namespace {
constexpr double kPi = 3.14159265358979323846;

struct UnionFind {
  std::vector<std::uint32_t> parent;
  explicit UnionFind(std::size_t n) : parent(n) { std::iota(parent.begin(), parent.end(), 0u); }
  std::uint32_t find(std::uint32_t x) {
    while (parent[x] != x) {
      parent[x] = parent[parent[x]];
      x = parent[x];
    }
    return x;
  }
  void unite(std::uint32_t a, std::uint32_t b) { parent[find(a)] = find(b); }
};
}  // namespace

double distanceToSegment(const Point3& p, const Point3& a, const Point3& b) {
  const Point3 ab = b - a;
  const double len2 = dot(ab, ab);
  double t = len2 > 0.0 ? dot(p - a, ab) / len2 : 0.0;
  t = std::clamp(t, 0.0, 1.0);
  return distance(p, a + ab * t);
}

Topology buildTopology(const TriangleMesh& solid, double featureAngleDeg) {
  Topology topo;
  const std::size_t nTri = solid.triangles.size();
  topo.triNormal.resize(nTri);
  topo.triCentroid.resize(nTri);
  topo.triEdges.resize(nTri);

  std::map<std::pair<std::uint32_t, std::uint32_t>, int> index;
  for (std::size_t t = 0; t < nTri; ++t) {
    const auto& tri = solid.triangles[t];
    const Point3& p0 = solid.points[tri[0]];
    const Point3& p1 = solid.points[tri[1]];
    const Point3& p2 = solid.points[tri[2]];
    topo.triNormal[t] = normalized(cross(p1 - p0, p2 - p0));
    topo.triCentroid[t] = (p0 + p1 + p2) * (1.0 / 3.0);

    for (int i = 0; i < 3; ++i) {
      std::uint32_t u = tri[i], v = tri[(i + 1) % 3];
      if (u > v) std::swap(u, v);
      auto [it, inserted] = index.try_emplace({u, v}, static_cast<int>(topo.edges.size()));
      if (inserted) {
        Edge e;
        e.a = u;
        e.b = v;
        topo.edges.push_back(e);
        topo.edgeTris.emplace_back();
      }
      topo.triEdges[t][i] = it->second;
      topo.edgeTris[it->second].push_back(static_cast<int>(t));
    }
  }

  const double cosFeature = std::cos(featureAngleDeg * kPi / 180.0);
  for (std::size_t ei = 0; ei < topo.edges.size(); ++ei) {
    Edge& e = topo.edges[ei];
    const auto& tris = topo.edgeTris[ei];
    if (tris.size() == 1) {
      ++topo.openEdges;
      continue;
    }
    if (tris.size() > 2) {
      ++topo.nonManifoldEdges;
      continue;
    }
    const int t0 = tris[0], t1 = tris[1];
    const Point3& n0 = topo.triNormal[t0];
    const Point3& n1 = topo.triNormal[t1];
    const double c = std::clamp(dot(n0, n1), -1.0, 1.0);
    e.dihedralDeg = std::acos(c) * 180.0 / kPi;
    e.sharp = c < cosFeature;
    // Convexity on the solid: each face's plane lies on the outside of the other face's
    // centroid, i.e. the opposite face bends into the solid. Summed for symmetry.
    const Point3 d01 = topo.triCentroid[t1] - topo.triCentroid[t0];
    const double s = dot(n0, d01) - dot(n1, d01);
    e.convex = s < 0.0;
  }
  return topo;
}

namespace {

// Candidate edges: convex on the solid with dihedral above `angleDeg`.
std::vector<int> convexCandidates(const Topology& topo, double angleDeg) {
  const double cosThreshold = std::cos(angleDeg * kPi / 180.0);
  std::vector<int> cand;
  for (std::size_t i = 0; i < topo.edges.size(); ++i) {
    const Edge& e = topo.edges[i];
    if (e.convex && topo.edgeTris[i].size() == 2 &&
        std::cos(e.dihedralDeg * kPi / 180.0) < cosThreshold) {
      cand.push_back(static_cast<int>(i));
    }
  }
  return cand;
}

// Marks the connected chain (edges sharing a vertex) of `cand` that is nearest to p.
// Returns the distance to that chain, or infinity if there are no candidates.
double markNearestChain(const TriangleMesh& solid, const Topology& topo, const std::vector<int>& cand,
                        UnionFind& uf, const Point3& p, std::vector<char>& barrier) {
  if (cand.empty()) return std::numeric_limits<double>::infinity();
  double best = std::numeric_limits<double>::infinity();
  int bestEdge = -1;
  for (int ei : cand) {
    const Edge& e = topo.edges[ei];
    const double d = distanceToSegment(p, solid.points[e.a], solid.points[e.b]);
    if (d < best) {
      best = d;
      bestEdge = ei;
    }
  }
  const std::uint32_t comp = uf.find(topo.edges[bestEdge].a);
  for (int ei : cand) {
    if (uf.find(topo.edges[ei].a) == comp) barrier[ei] = 1;
  }
  return best;
}

}  // namespace

BarrierResult selectBarrier(const TriangleMesh& solid, const Topology& topo,
                            const std::vector<Point3>& rimPoints, double maxDistance,
                            double smoothAngleDeg) {
  BarrierResult res;
  res.barrier.assign(topo.edges.size(), 0);
  res.rimDistance.assign(rimPoints.size(), -1.0);

  // Sharp = dihedral above the configured feature angle (flagged in buildTopology).
  std::vector<int> sharp;
  for (std::size_t i = 0; i < topo.edges.size(); ++i) {
    if (topo.edges[i].sharp && topo.edges[i].convex && topo.edgeTris[i].size() == 2) {
      sharp.push_back(static_cast<int>(i));
    }
  }
  const std::vector<int> smooth = convexCandidates(topo, smoothAngleDeg);

  UnionFind sharpUf(solid.points.size());
  for (int ei : sharp) sharpUf.unite(topo.edges[ei].a, topo.edges[ei].b);
  UnionFind smoothUf(solid.points.size());
  for (int ei : smooth) smoothUf.unite(topo.edges[ei].a, topo.edges[ei].b);

  for (std::size_t r = 0; r < rimPoints.size(); ++r) {
    const double d = markNearestChain(solid, topo, sharp, sharpUf, rimPoints[r], res.barrier);
    if (d <= maxDistance) {
      res.rimDistance[r] = d;
      continue;
    }
    // No sharp rim here: a tangent (filleted) rim. Use the smooth-candidate chain instead.
    const double ds = markNearestChain(solid, topo, smooth, smoothUf, rimPoints[r], res.barrier);
    res.rimDistance[r] = std::min(d, ds);
  }
  return res;
}

std::vector<char> floodFill(const Topology& topo, int seedTri, const std::vector<char>& barrier) {
  const std::size_t nTri = topo.triEdges.size();
  std::vector<char> visited(nTri, 0);
  if (seedTri < 0 || static_cast<std::size_t>(seedTri) >= nTri) return visited;

  std::queue<int> q;
  visited[seedTri] = 1;
  q.push(seedTri);
  while (!q.empty()) {
    const int t = q.front();
    q.pop();
    for (int side = 0; side < 3; ++side) {
      const int ei = topo.triEdges[t][side];
      if (barrier[ei]) continue;
      for (int nb : topo.edgeTris[ei]) {
        if (!visited[nb]) {
          visited[nb] = 1;
          q.push(nb);
        }
      }
    }
  }
  return visited;
}

}  // namespace fluidx::mesh_detail
