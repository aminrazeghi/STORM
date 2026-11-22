#include "VtkIo.hpp"

#include <vtkCellArray.h>
#include <vtkCellLocator.h>
#include <vtkNew.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkSmartPointer.h>
#include <vtkStaticCleanPolyData.h>
#include <vtkSTLReader.h>
#include <vtkTriangleFilter.h>

namespace fluidx::mesh_detail {

namespace {

vtkSmartPointer<vtkPolyData> toPolyData(const TriangleMesh& mesh) {
  auto points = vtkSmartPointer<vtkPoints>::New();
  points->SetNumberOfPoints(static_cast<vtkIdType>(mesh.points.size()));
  for (std::size_t i = 0; i < mesh.points.size(); ++i) {
    const Point3& p = mesh.points[i];
    points->SetPoint(static_cast<vtkIdType>(i), p.x, p.y, p.z);
  }
  auto polys = vtkSmartPointer<vtkCellArray>::New();
  for (const auto& t : mesh.triangles) {
    polys->InsertNextCell(3);
    polys->InsertCellPoint(t[0]);
    polys->InsertCellPoint(t[1]);
    polys->InsertCellPoint(t[2]);
  }
  auto pd = vtkSmartPointer<vtkPolyData>::New();
  pd->SetPoints(points);
  pd->SetPolys(polys);
  return pd;
}

}  // namespace

bool readStlWithVtk(const std::string& path, TriangleMesh& out, std::string& error) {
  vtkNew<vtkSTLReader> reader;
  reader->SetFileName(path.c_str());
  reader->Update();
  vtkPolyData* raw = reader->GetOutput();
  if (raw == nullptr || raw->GetNumberOfCells() == 0) {
    error = "could not read any triangles from STL: " + path;
    return false;
  }

  // vtkStaticCleanPolyData merges coincident points as vtkCleanPolyData does, but
  // vtkCleanPolyData (VTK 9.6) never frees its point map while merging, leaking 8 bytes
  // a point on every read. Its own default destructor never frees the merging array's
  // name, which its constructor sets to "", so that goes first.
  vtkNew<vtkStaticCleanPolyData> clean;
  clean->SetMergingArray(nullptr);
  clean->SetInputConnection(reader->GetOutputPort());
  clean->ConvertPolysToLinesOff();
  clean->Update();

  vtkNew<vtkTriangleFilter> tri;
  tri->SetInputConnection(clean->GetOutputPort());
  tri->Update();
  vtkPolyData* pd = tri->GetOutput();

  out = TriangleMesh{};
  const vtkIdType nPts = pd->GetNumberOfPoints();
  out.points.reserve(static_cast<std::size_t>(nPts));
  for (vtkIdType i = 0; i < nPts; ++i) {
    double p[3];
    pd->GetPoint(i, p);
    out.points.push_back({p[0], p[1], p[2]});
  }

  vtkCellArray* polys = pd->GetPolys();
  out.triangles.reserve(static_cast<std::size_t>(polys->GetNumberOfCells()));
  vtkIdType npts = 0;
  const vtkIdType* ids = nullptr;
  polys->InitTraversal();
  while (polys->GetNextCell(npts, ids)) {
    if (npts != 3) continue;  // tri filter guarantees triangles; be defensive
    out.triangles.push_back({static_cast<std::uint32_t>(ids[0]), static_cast<std::uint32_t>(ids[1]),
                             static_cast<std::uint32_t>(ids[2])});
  }
  if (out.triangles.empty()) {
    error = "STL contains no triangles after cleaning: " + path;
    return false;
  }
  return true;
}

int nearestTriangle(const TriangleMesh& mesh, const Point3& p) {
  if (mesh.triangles.empty()) return -1;
  auto pd = toPolyData(mesh);
  vtkNew<vtkCellLocator> locator;
  locator->SetDataSet(pd);
  locator->BuildLocator();
  double closest[3];
  vtkIdType cellId = -1;
  int subId = 0;
  double dist2 = 0.0;
  const double query[3] = {p.x, p.y, p.z};
  locator->FindClosestPoint(query, closest, cellId, subId, dist2);
  return static_cast<int>(cellId);
}

}  // namespace fluidx::mesh_detail
