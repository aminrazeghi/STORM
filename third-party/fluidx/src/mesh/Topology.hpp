// Triangle-mesh topology for the mesh backend: adjacency, edge classification
// (convex/concave on the solid), barrier selection and the wetted flood fill.
// Pure C++ on TriangleMesh; no VTK types.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

#include "fluidx/Geometry.hpp"

namespace fluidx::mesh_detail {

struct Edge {
  std::uint32_t a = 0, b = 0;        // sorted vertex pair (a < b)
  bool sharp = false;                // dihedral angle above the feature angle
  bool convex = false;               // convex when seen from the solid
  double dihedralDeg = 0.0;          // valid for manifold edges only
};

struct Topology {
  std::vector<Edge> edges;
  std::vector<std::vector<int>> edgeTris;    // all triangles incident to each edge
  std::vector<std::array<int, 3>> triEdges;  // edge index for each triangle side
  std::vector<Point3> triNormal;             // unit normals of the input (solid-outward)
  std::vector<Point3> triCentroid;
  int openEdges = 0;
  int nonManifoldEdges = 0;
};

// Builds edges, adjacency and per-edge sharp/convex classification from a solid's
// outward-oriented triangle mesh.
Topology buildTopology(const TriangleMesh& solid, double featureAngleDeg);

struct BarrierResult {
  std::vector<char> barrier;          // per edge: true for edges that must not be crossed
  std::vector<double> rimDistance;    // per rim point: distance to the chain used
};

// Marks, for each rim point, the connected chain of convex edges nearest to it.
// Sharp rims are found first. A rim point with no sharp convex edge within maxDistance
// falls back to convex edges with a dihedral angle above smoothAngleDeg, which is how a
// tangent (filleted) rim appears in a tessellation.
BarrierResult selectBarrier(const TriangleMesh& solid, const Topology& topo,
                            const std::vector<Point3>& rimPoints, double maxDistance,
                            double smoothAngleDeg);

// Breadth-first flood over triangles from `seedTri`, never crossing a barrier edge.
// Returns per-triangle membership.
std::vector<char> floodFill(const Topology& topo, int seedTri, const std::vector<char>& barrier);

// Distance from point p to the segment ab.
double distanceToSegment(const Point3& p, const Point3& a, const Point3& b);

}  // namespace fluidx::mesh_detail
