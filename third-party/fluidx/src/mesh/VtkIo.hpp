// VTK-based input for the mesh backend: STL reading with point merging and the
// nearest-triangle query. Implementation-only header; no VTK types leak out.
#pragma once

#include <string>

#include "fluidx/Geometry.hpp"

namespace fluidx::mesh_detail {

// Reads an STL (ASCII or binary) with vtkSTLReader, merges coincident points with
// vtkStaticCleanPolyData and triangulates. Returns false and sets `error` on failure.
bool readStlWithVtk(const std::string& path, TriangleMesh& out, std::string& error);

// Index of the triangle nearest to p (vtkCellLocator). Returns -1 if the mesh is empty.
int nearestTriangle(const TriangleMesh& mesh, const Point3& p);

}  // namespace fluidx::mesh_detail
