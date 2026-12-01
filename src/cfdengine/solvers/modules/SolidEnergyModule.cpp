#include "SolidEnergyModule.h"

#include "../ForkAdapter.h"
#include "../ICaseLayout.h"
#include "../scope/ScopePath.h"

namespace {

const QStringList kProperties = {QStringLiteral("kappa"), QStringLiteral("rho"), QStringLiteral("Cp")};

} // namespace

double SolidEnergyModule::thermalDiffusivity(const QJsonObject &material) {
  for (const QString &key : kProperties) {
    if (!material.value(key).isDouble() || material.value(key).toDouble() <= 0)
      return 0;
  }
  return material.value(QStringLiteral("kappa")).toDouble() /
         (material.value(QStringLiteral("rho")).toDouble() * material.value(QStringLiteral("Cp")).toDouble());
}

QList<Issue> SolidEnergyModule::validate(const EffectiveRegion &region) const {
  QList<Issue> issues;
  const QString materialPath = ScopePath::region(region.name) + QStringLiteral("/material");
  // Each property the thermal diffusivity is made of, above 0
  for (const QString &key : kProperties) {
    const QJsonValue value = region.material.value(key);
    if (!value.isDouble())
      issues << Issue::error(QStringLiteral("The material %1 has no %2, which the thermal diffusivity needs.").arg(region.materialName, key),
                             materialPath);
    else if (value.toDouble() <= 0)
      issues << Issue::error(QStringLiteral("The material %1's %2 must be above 0.").arg(region.materialName, key), materialPath);
  }
  return issues;
}

QList<Issue> SolidEnergyModule::contribute(const ModuleContext &context) const {
  if (context.layout.multiRegion())
    return {Issue::notImplemented(QStringLiteral("heat conduction in a solid region of a multi-region case"))};
  const double diffusivity = thermalDiffusivity(context.region.material);
  context.file(context.adapter.name(ForkName::TransportDict))
      .root.set(QStringLiteral("DT"), QStringLiteral("DT [0 2 -1 0 0 0 0] %1").arg(diffusivity, 0, 'g', 6));
  // As the flange has them in both forks; the defaults cover grad(T)
  context.schemes().sub(QStringLiteral("laplacianSchemes")).set(QStringLiteral("laplacian(DT,T)"), QStringLiteral("Gauss linear corrected"));
  context.linearSolver(QStringLiteral("T"))
      .set(QStringLiteral("solver"), QStringLiteral("PCG"))
      .set(QStringLiteral("preconditioner"), QStringLiteral("DIC"))
      .set(QStringLiteral("tolerance"), 1e-06)
      .set(QStringLiteral("relTol"), 0);
  return {};
}
