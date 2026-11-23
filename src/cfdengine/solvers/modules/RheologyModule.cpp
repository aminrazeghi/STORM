#include "RheologyModule.h"

#include "../ForkAdapter.h"
#include "../ICaseLayout.h"

QList<Issue> RheologyModule::contribute(const ModuleContext &context) const {
  const QString model = context.region.option(id(), QStringLiteral("model")).toString();
  if (model != QLatin1String("Newtonian"))
    return {Issue::notImplemented(QStringLiteral("non-Newtonian viscosity (%1)").arg(model))};
  // Only where the flow module put a single fluid's nu: a compressible solver's viscosity
  // is in its thermophysical properties, and VoF writes each phase's model itself (in
  // ESI's case into the same transportProperties)
  // (Foundation's physicalProperties is also a buoyant fluid's thermophysical properties,
  // whose viscosity is its transport's mu)
  const QString path = context.layout.pathFor(context.adapter.name(ForkName::TransportDict), context.region.name);
  if (!context.region.materialName.isEmpty() && context.region.hasModule(QStringLiteral("incompressibleFlow")) &&
      context.builder.contains(path))
    context.builder.file(path).root.set(context.adapter.name(ForkName::ViscosityModelKey),
                                        context.adapter.name(ForkName::NewtonianViscosity));
  return {};
}
