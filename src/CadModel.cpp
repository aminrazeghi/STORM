#include "CadModel.h"
#include "cfdengine/GeometryConverter.h"

#ifdef STORM_HAS_FLUIDX

#include <fluidx/vtk.hpp>

#include <BRepBuilderAPI_Copy.hxx>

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
    loaded->bodies.push_back(mesh);
  }
  return loaded;
}

#endif // STORM_HAS_FLUIDX
