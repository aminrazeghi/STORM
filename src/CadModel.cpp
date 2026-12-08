#include "CadModel.h"
#include "Logger.h"
#include "cfdengine/GeometryConverter.h"

#ifdef STORM_HAS_FLUIDX

#include <fluidx/vtk.hpp>

#include <BRepBuilderAPI_Copy.hxx>

#include <vtkAppendPolyData.h>
#include <vtkCellData.h>
#include <vtkIntArray.h>
#include <vtkNew.h>

#include <QDateTime>
#include <QFileInfo>

#include <algorithm>

QString cadModelKey(const QString &path) {
  const QFileInfo info(path);
  return QStringLiteral("%1|%2|%3").arg(info.absoluteFilePath()).arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
}

double cadDisplayDeflection(const fluidx::BBox &box) { return std::max(1e-3, 1.5e-3 * box.diagonal()); }

std::shared_ptr<CadModel> loadCadModel(const QString &path, const fluidx::Progress *progress) {
  auto loaded = std::make_shared<CadModel>();
  loaded->key = cadModelKey(path);
  {
    const std::lock_guard<std::mutex> lock(GeometryConverter::stepExchangeMutex());
    loaded->model = std::make_shared<fluidx::Model>(fluidx::Model::load(QFileInfo(path).absoluteFilePath().toStdString(), progress));
  }
  const double deflection = cadDisplayDeflection(loaded->model->bbox());
  const auto &bodies = loaded->model->bodies();
  for (const fluidx::Body &body : bodies) {
    if (progress) {
      progress->check();
      progress->report(double(body.index) / double(std::max<size_t>(1, bodies.size())), "meshing bodies");
    }
    // Of a copy: a body meshed in place made OpenCASCADE's boolean fail on fluidx's globe
    // valve ("BuilderFailed"), where the same body unmeshed extracts its fluid
    const TopoDS_Shape copy = BRepBuilderAPI_Copy(body.shape, false, false).Shape();
    CadModel::Body mesh;
    mesh.surface = fluidx::vtk::surface(copy, {deflection, 0.35, true});
    mesh.edges = fluidx::vtk::edges(copy, {deflection, 0.35, false});
    // Which body each triangle and edge is of, kept through the merge below, so the view
    // colours, hides, and picks bodies in the one shape it draws
    for (vtkPolyData *data : {mesh.surface.Get(), mesh.edges.Get()}) {
      if (!data)
        continue;
      vtkNew<vtkIntArray> index;
      index->SetName(kCadBodyArray);
      index->SetNumberOfTuples(data->GetNumberOfCells());
      index->FillValue(int(loaded->bodies.size()));
      data->GetCellData()->AddArray(index);
    }
    loaded->bodies.push_back(mesh);
  }
  vtkNew<vtkAppendPolyData> surfaces, edges;
  for (const CadModel::Body &body : loaded->bodies) {
    if (body.surface && body.surface->GetNumberOfCells() > 0)
      surfaces->AddInputData(body.surface);
    if (body.edges && body.edges->GetNumberOfCells() > 0)
      edges->AddInputData(body.edges);
  }
  const auto merged = [](vtkAppendPolyData &append) {
    auto data = vtkSmartPointer<vtkPolyData>::New();
    if (append.GetNumberOfInputConnections(0) > 0) {
      append.Update();
      data->ShallowCopy(append.GetOutput());
    }
    return data;
  };
  loaded->surface = merged(*surfaces);
  loaded->edges = merged(*edges);
  const vtkIdType triangles = loaded->surface->GetNumberOfPolys() + loaded->surface->GetNumberOfStrips();
  const vtkIdType lines = loaded->edges->GetNumberOfLines();
  Logger::info(QStringLiteral("%1 shown as %2 bodies: %3 triangles and %4 edge segments, at a deflection of %5 mm")
                   .arg(QFileInfo(path).fileName()).arg(bodies.size()).arg(triangles).arg(lines)
                   .arg(deflection, 0, 'g', 3));
  return loaded;
}

#endif // STORM_HAS_FLUIDX
