#ifndef SOLIDTHERMOMODULE_H
#define SOLIDTHERMOMODULE_H

#include "../IPhysicsModule.h"

/**
 * A solid region of a conjugate heat transfer case: heat conducted through it, solved as
 * the sensible enthalpy h, with heSolidThermo of the region's material (conductivity κ,
 * density ρ, specific heat Cp), as v2606's heatTransfer/chtMultiRegionSimpleFoam tutorials
 * (snappyMultiRegionHeater, multiRegionHeaterRadiation) have it: constIso transport,
 * hConst, rhoConst, in constant/<region>/thermophysicalProperties; its fields are T and the
 * p the model reads (catalog/modules.json). Foundation's solid (constSolidThermo, solving e)
 * is not written yet.
 */
class SolidThermoModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("solidThermo"); }
  QList<Issue> validate(const EffectiveRegion &region) const override;
  QList<Issue> contribute(const ModuleContext &context) const override;
};

#endif // !SOLIDTHERMOMODULE_H
