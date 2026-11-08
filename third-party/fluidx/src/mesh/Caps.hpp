// Cap builders for the mesh backend. Each returns triangles whose local indices
// refer to `points` (indices < rim-count reuse the rim vertices; new vertices are
// appended). The caller maps local indices to the global point array.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "fluidx/Geometry.hpp"

namespace fluidx::mesh_detail {

using Tri = std::array<std::uint32_t, 3>;

// Ear-clipping triangulation of a simple polygon given in CCW order about `normal`.
// Triangles keep the polygon orientation (normal = triangle normal). Returns false if
// the polygon cannot be triangulated (self-intersecting or degenerate input).
bool triangulatePolygon(const std::vector<Point3>& polygon, const Point3& normal,
                        std::vector<Tri>& tris);

// Planar cap: ear-clipping on the rim polygon, rim vertices only (no new points).
bool planarCap(const std::vector<Point3>& rim, const Point3& normal, std::vector<Tri>& tris);

// Disc cap: `segments` points on a circle of `radius` around `center` in the plane
// normal to `normal`, fanned from the center. New points are appended to `newPoints`
// with local indices starting at `baseIndex`. Triangles are oriented along `normal`.
void discCap(const Point3& center, const Point3& normal, double radius, int segments,
             std::uint32_t baseIndex, std::vector<Point3>& newPoints, std::vector<Tri>& tris);

// Non-planar cap via PMP's Liepa hole filling (triangulate, refine, fair) on the open
// wetted surface. `surface` is the wetted triangulation (fluid-outward orientation).
// `loop` lists the boundary vertices of the hole in any order. On success, returns the
// new triangles in global vertex indices and the new positions (appended, in order).
struct FillResult {
  bool ok = false;
  std::string error;
  std::vector<Point3> newPoints;   // appended after the existing points, in order
  std::vector<Tri> tris;           // global indices; new vertices are numPoints + k
};
FillResult fillHole(const std::vector<Point3>& points, const std::vector<Tri>& surface,
                    const std::vector<std::uint32_t>& loop);

}  // namespace fluidx::mesh_detail
