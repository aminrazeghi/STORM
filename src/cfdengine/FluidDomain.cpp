#include "FluidDomain.h"
#include "GeometryConverter.h"

#ifdef STORM_HAS_FLUIDX

#include <fluidx/io.hpp>
#include <fluidx/progress.hpp>

#include <QDir>
#include <QFile>
#include <QObject>

#include <BRepBuilderAPI_Copy.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRep_Builder.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>

#include <algorithm>
#include <cmath>
#include <map>

bool fluidDomainAvailable() { return true; }

namespace {

bool kept(const fluidx::Result &result, int region) {
  return std::find(result.kept.begin(), result.kept.end(), region) != result.kept.end();
}

bool inside(const fluidx::Result &result, const fluidx::Vec3 &p) {
  const gp_Pnt point(p[0], p[1], p[2]);
  for (const fluidx::Region &region : result.regions) {
    if (!kept(result, region.id) || region.shape.IsNull())
      continue;
    for (TopExp_Explorer solids(region.shape, TopAbs_SOLID); solids.More(); solids.Next()) {
      BRepClass3d_SolidClassifier classifier(solids.Current(), point, 1e-7);
      if (classifier.State() == TopAbs_IN)
        return true;
    }
  }
  return false;
}

} // namespace

bool pointInsideFluid(const fluidx::Result &result, std::array<double, 3> *point) {
  try {
    // Just inside each port, which is where the flow enters: a fraction of its size in
    for (const fluidx::PortFace &port : result.port_faces) {
      if (!kept(result, port.region) || !(port.area > 0))
        continue;
      const double size = std::sqrt(port.area / 3.14159265358979323846);
      for (const double fraction : {0.5, 0.25, 1.0, 0.1}) {
        const fluidx::Vec3 p{port.centroid[0] - fraction * size * port.outward_normal[0],
                             port.centroid[1] - fraction * size * port.outward_normal[1],
                             port.centroid[2] - fraction * size * port.outward_normal[2]};
        if (inside(result, p)) {
          *point = p;
          return true;
        }
      }
    }
    for (const fluidx::Region &region : result.regions) {
      if (!kept(result, region.id))
        continue;
      if (inside(result, region.center)) {
        *point = region.center;
        return true;
      }
      if (region.bbox.valid()) {
        const fluidx::Vec3 middle{0.5 * (region.bbox.min[0] + region.bbox.max[0]), 0.5 * (region.bbox.min[1] + region.bbox.max[1]),
                                  0.5 * (region.bbox.min[2] + region.bbox.max[2])};
        if (inside(result, middle)) {
          *point = middle;
          return true;
        }
      }
    }
  } catch (const Standard_Failure &) {
  }
  return false;
}

bool saveFluidDomain(const fluidx::Result &result, const QString &directory, const QString &name, SavedFluidDomain *saved,
                     QString *error) {
  if (result.fluid.IsNull() || result.kept.empty()) {
    *error = QObject::tr("There is no fluid to save: extract it, and keep at least one region.");
    return false;
  }
  const QDir out(directory);
  if (!out.mkpath(QStringLiteral("ports"))) {
    *error = QObject::tr("Cannot create %1").arg(out.filePath(QStringLiteral("ports")));
    return false;
  }
  try {
    const std::lock_guard<std::mutex> lock(GeometryConverter::stepExchangeMutex());
    fluidx::writeStep(result.fluid, out.filePath(name + QStringLiteral(".step")).toStdString(), name.toStdString());
    // The faces of each opening's port, over every kept region, as one file
    std::map<int, TopoDS_Compound> ports;
    BRep_Builder builder;
    for (const fluidx::PortFace &port : result.port_faces) {
      if (!kept(result, port.region) || port.shape.IsNull())
        continue;
      if (!ports.count(port.opening)) {
        TopoDS_Compound compound;
        builder.MakeCompound(compound);
        ports[port.opening] = compound;
      }
      builder.Add(ports[port.opening], port.shape);
    }
    saved->ports.clear();
    for (const auto &[opening, compound] : ports) {
      const QString portName = QStringLiteral("port_%1").arg(opening);
      fluidx::writeStep(compound, out.filePath(QStringLiteral("ports/") + portName + QStringLiteral(".step")).toStdString(),
                        portName.toStdString());
      saved->ports << portName;
    }
  } catch (const std::exception &failure) {
    *error = QObject::tr("Cannot write the fluid domain: %1").arg(QString::fromUtf8(failure.what()));
    return false;
  } catch (const Standard_Failure &failure) {
    *error = QObject::tr("OpenCASCADE failed writing the fluid domain: %1").arg(QString::fromUtf8(failure.GetMessageString()));
    return false;
  }
  std::array<double, 3> point{};
  saved->hasLocation = pointInsideFluid(result, &point);
  // The STEP reader's millimetres to metres
  for (int axis = 0; axis < 3; ++axis)
    saved->location[size_t(axis)] = point[size_t(axis)] * 0.001;
  return true;
}

#else

bool fluidDomainAvailable() { return false; }

#endif // STORM_HAS_FLUIDX
