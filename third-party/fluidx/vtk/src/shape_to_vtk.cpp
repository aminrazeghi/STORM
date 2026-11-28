#include "fluidx/vtk.hpp"
#include "fluidx/openings.hpp"

#include <cmath>

#include <vtkCellArray.h>
#include <vtkFloatArray.h>
#include <vtkIntArray.h>
#include <vtkPointData.h>
#include <vtkCellData.h>
#include <vtkPoints.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepBndLib.hxx>
#include <BRepLib_ToolTriangulatedShape.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <Poly_Polygon3D.hxx>
#include <Poly_PolygonOnTriangulation.hxx>
#include <Poly_Triangulation.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax2.hxx>

namespace fluidx::vtk {
namespace {

double defaultDeflection(const TopoDS_Shape& s, const MeshOptions& o) {
  if (o.deflection > 0) return o.deflection;
  Bnd_Box b;
  BRepBndLib::Add(s, b);
  if (b.IsVoid()) return 0.1;
  return std::max(1e-4, 1e-3 * std::sqrt(b.SquareExtent()));
}

void mesh(const TopoDS_Shape& s, const MeshOptions& o) {
  BRepMesh_IncrementalMesh m(s, defaultDeflection(s, o), Standard_False, o.angle, Standard_True);
}

}  // namespace

vtkSmartPointer<vtkPolyData> surface(const TopoDS_Shape& shape, const MeshOptions& o) {
  auto pd = vtkSmartPointer<vtkPolyData>::New();
  if (shape.IsNull()) return pd;
  mesh(shape, o);

  auto pts = vtkSmartPointer<vtkPoints>::New();
  pts->SetDataTypeToDouble();
  auto tris = vtkSmartPointer<vtkCellArray>::New();
  auto faceIds = vtkSmartPointer<vtkIntArray>::New();
  faceIds->SetName("face_id");
  auto normals = vtkSmartPointer<vtkFloatArray>::New();
  normals->SetName("Normals");
  normals->SetNumberOfComponents(3);

  TopTools_IndexedMapOfShape faces;
  TopExp::MapShapes(shape, TopAbs_FACE, faces);
  for (int fi = 1; fi <= faces.Extent(); ++fi) {
    const TopoDS_Face& f = TopoDS::Face(faces(fi));
    TopLoc_Location loc;
    Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(f, loc);
    if (tri.IsNull()) continue;
    const gp_Trsf tr = loc.Transformation();
    const bool reversed = f.Orientation() == TopAbs_REVERSED;
    if (o.normals) BRepLib_ToolTriangulatedShape::ComputeNormals(f, tri);

    const vtkIdType base = pts->GetNumberOfPoints();
    for (int i = 1; i <= tri->NbNodes(); ++i) {
      const gp_Pnt p = tri->Node(i).Transformed(tr);
      pts->InsertNextPoint(p.X(), p.Y(), p.Z());
      if (o.normals) {
        gp_Dir n = tri->HasNormals() ? gp_Dir(tri->Normal(i)) : gp_Dir(0, 0, 1);
        n.Transform(tr);
        if (reversed) n.Reverse();
        normals->InsertNextTuple3(n.X(), n.Y(), n.Z());
      }
    }
    for (int i = 1; i <= tri->NbTriangles(); ++i) {
      int a, b, c;
      tri->Triangle(i).Get(a, b, c);
      if (reversed) std::swap(b, c);
      const vtkIdType ids[3] = {base + a - 1, base + b - 1, base + c - 1};
      tris->InsertNextCell(3, ids);
      faceIds->InsertNextValue(fi - 1);
    }
  }
  pd->SetPoints(pts);
  pd->SetPolys(tris);
  pd->GetCellData()->AddArray(faceIds);
  pd->GetCellData()->SetActiveScalars("face_id");
  if (o.normals) pd->GetPointData()->SetNormals(normals);
  return pd;
}

vtkSmartPointer<vtkPolyData> edges(const TopoDS_Shape& shape, const MeshOptions& o) {
  auto pd = vtkSmartPointer<vtkPolyData>::New();
  if (shape.IsNull()) return pd;
  const double defl = defaultDeflection(shape, o);
  auto pts = vtkSmartPointer<vtkPoints>::New();
  pts->SetDataTypeToDouble();
  auto lines = vtkSmartPointer<vtkCellArray>::New();
  auto edgeIds = vtkSmartPointer<vtkIntArray>::New();
  edgeIds->SetName("edge_id");

  TopTools_IndexedMapOfShape es;
  TopExp::MapShapes(shape, TopAbs_EDGE, es);
  for (int ei = 1; ei <= es.Extent(); ++ei) {
    const TopoDS_Edge& e = TopoDS::Edge(es(ei));
    if (BRep_Tool::Degenerated(e)) continue;
    std::vector<gp_Pnt> poly;
    try {
      BRepAdaptor_Curve c(e);
      GCPnts_TangentialDeflection d(c, o.angle, defl, 2);
      for (int i = 1; i <= d.NbPoints(); ++i) poly.push_back(d.Value(i));
    } catch (const Standard_Failure&) {
      continue;
    }
    if (poly.size() < 2) continue;
    std::vector<vtkIdType> ids;
    for (const auto& p : poly) ids.push_back(pts->InsertNextPoint(p.X(), p.Y(), p.Z()));
    lines->InsertNextCell(static_cast<vtkIdType>(ids.size()), ids.data());
    edgeIds->InsertNextValue(ei - 1);
  }
  pd->SetPoints(pts);
  pd->SetLines(lines);
  pd->GetCellData()->AddArray(edgeIds);
  return pd;
}

vtkSmartPointer<vtkPolyData> plugSurface(const Plug& plug, int res) {
  auto pd = vtkSmartPointer<vtkPolyData>::New();
  auto pts = vtkSmartPointer<vtkPoints>::New();
  auto polys = vtkSmartPointer<vtkCellArray>::New();
  const auto xy = plugCrossAxes(plug);
  const gp_Vec x(xy[0][0], xy[0][1], xy[0][2]), y(xy[1][0], xy[1][1], xy[1][2]);
  const gp_Vec z(gp_Dir(plug.axis[0], plug.axis[1], plug.axis[2]));
  const gp_Pnt o(plug.base[0], plug.base[1], plug.base[2]);
  // a box is a 4-sided "cylinder" through its corners
  std::vector<std::pair<double, double>> ring;
  if (plug.isBox()) {
    const double a = 0.5 * plug.width, b = 0.5 * plug.height;
    ring = {{-a, -b}, {a, -b}, {a, b}, {-a, b}};
  } else {
    res = std::max(8, res);
    for (int i = 0; i < res; ++i) {
      const double t = 2 * M_PI * i / res;
      ring.emplace_back(plug.radius * std::cos(t), plug.radius * std::sin(t));
    }
  }
  const int n = static_cast<int>(ring.size());
  for (int end = 0; end < 2; ++end) {
    const gp_Pnt c = o.Translated(z * (end * plug.length));
    for (const auto& [u, v] : ring) {
      const gp_Pnt p = c.Translated(x * u + y * v);
      pts->InsertNextPoint(p.X(), p.Y(), p.Z());
    }
  }
  for (int i = 0; i < n; ++i) {
    const vtkIdType j = (i + 1) % n;
    const vtkIdType quad[4] = {i, j, n + j, n + i};
    polys->InsertNextCell(4, quad);
  }
  std::vector<vtkIdType> cap0, cap1;
  for (int i = n - 1; i >= 0; --i) cap0.push_back(i);
  for (int i = 0; i < n; ++i) cap1.push_back(n + i);
  polys->InsertNextCell(n, cap0.data());
  polys->InsertNextCell(n, cap1.data());
  pd->SetPoints(pts);
  pd->SetPolys(polys);
  return pd;
}

}  // namespace fluidx::vtk
