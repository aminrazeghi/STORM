#include "ModuleFactory.h"

#include "modules/CompressibleFlowModule.h"
#include "modules/DriftFluxModule.h"
#include "modules/EnergyModule.h"
#include "modules/GravityModule.h"
#include "modules/IncompressibleFlowModule.h"
#include "modules/MultiphaseEulerModule.h"
#include "modules/RheologyModule.h"
#include "modules/SolidEnergyModule.h"
#include "modules/SolidThermoModule.h"
#include "modules/TurbulenceModule.h"
#include "modules/VoFModule.h"

#include <functional>

namespace {

const QList<std::pair<QString, std::function<std::unique_ptr<IPhysicsModule>()>>> &modules() {
  static const QList<std::pair<QString, std::function<std::unique_ptr<IPhysicsModule>()>>> kModules = {
      {QStringLiteral("incompressibleFlow"), [] { return std::make_unique<IncompressibleFlowModule>(); }},
      {QStringLiteral("compressibleFlow"), [] { return std::make_unique<CompressibleFlowModule>(); }},
      {QStringLiteral("energy"), [] { return std::make_unique<EnergyModule>(); }},
      {QStringLiteral("gravity"), [] { return std::make_unique<GravityModule>(); }},
      {QStringLiteral("turbulence"), [] { return std::make_unique<TurbulenceModule>(); }},
      {QStringLiteral("vof"), [] { return std::make_unique<VoFModule>(); }},
      {QStringLiteral("rheology"), [] { return std::make_unique<RheologyModule>(); }},
      {QStringLiteral("solidEnergy"), [] { return std::make_unique<SolidEnergyModule>(); }},
      {QStringLiteral("solidThermo"), [] { return std::make_unique<SolidThermoModule>(); }},
      {QStringLiteral("driftFlux"), [] { return std::make_unique<DriftFluxModule>(); }},
      {QStringLiteral("multiphaseEuler"), [] { return std::make_unique<MultiphaseEulerModule>(); }},
  };
  return kModules;
}

} // namespace

std::unique_ptr<IPhysicsModule> createPhysicsModule(const QString &id) {
  for (const auto &[moduleId, create] : modules()) {
    if (moduleId == id)
      return create();
  }
  return nullptr;
}

QStringList physicsModuleIds() {
  QStringList ids;
  for (const auto &entry : modules())
    ids << entry.first;
  return ids;
}
