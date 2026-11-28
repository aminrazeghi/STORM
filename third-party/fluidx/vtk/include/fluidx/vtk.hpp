#pragma once
// OCCT shapes -> VTK poly data, for showing fluidx results in a VTK scene.
#include <vtkPolyData.h>
#include <vtkSmartPointer.h>

#include <TopoDS_Shape.hxx>

#include "fluidx/types.hpp"

namespace fluidx::vtk {

struct MeshOptions {
  double deflection = 0;   // linear deflection; 0 = 0.1% of the shape's bounding box diagonal
  double angle = 0.35;     // angular deflection, radians
  bool normals = true;     // per-point normals (faces are split so creases stay sharp)
};

// Triangulated surface of a shape. Cell data:
//   "face_id"  (vtkIntArray)  0-based index of the B-rep face (TopExp::MapShapes order)
// Point data: "Normals" when options.normals is set.
vtkSmartPointer<vtkPolyData> surface(const TopoDS_Shape& shape, const MeshOptions& options = {});

// B-rep edges as polylines. Cell data "edge_id" (0-based TopExp::MapShapes order).
vtkSmartPointer<vtkPolyData> edges(const TopoDS_Shape& shape, const MeshOptions& options = {});

// Surface of a plug (cylinder or box).
vtkSmartPointer<vtkPolyData> plugSurface(const Plug& plug, int resolution = 48);

}  // namespace fluidx::vtk
