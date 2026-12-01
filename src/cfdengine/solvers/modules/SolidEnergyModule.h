#ifndef SOLIDENERGYMODULE_H
#define SOLIDENERGYMODULE_H

#include "../IPhysicsModule.h"

/**
 * Heat conduction in a solid region: T, by laplacianFoam's dT/dt = DT ∇²T. The thermal
 * diffusivity DT = κ / (ρ Cp) comes from the region's material (conductivity κ, density
 * ρ, specific heat Cp), written as basic/laplacianFoam/flange has it: ESI's
 * transportProperties (v2306, v2606) and Foundation's physicalProperties (12, where
 * laplacianFoam is a legacy solver), each as "DT DT [0 2 -1 0 0 0 0] <value>", which both
 * read; without its name Foundation's names the term laplacian(<value>,T). Its fields are
 * in catalog/modules.json. A solid region of a multi-region case is not written yet.
 */
class SolidEnergyModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("solidEnergy"); }
  QList<Issue> validate(const EffectiveRegion &region) const override;
  QList<Issue> contribute(const ModuleContext &context) const override;

  // κ / (ρ Cp), or 0 when the material lacks one of them or one is not above 0
  static double thermalDiffusivity(const QJsonObject &material);
};

#endif // !SOLIDENERGYMODULE_H
