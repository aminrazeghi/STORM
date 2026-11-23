#ifndef ENERGYMODULE_H
#define ENERGYMODULE_H

#include "../IPhysicsModule.h"

/**
 * The energy equation of a fluid: T, solved as the sensible enthalpy h, and alphat with
 * a turbulence model. Its fields are in catalog/modules.json; the thermophysical
 * properties are the compressibleFlow module's. This writes h's convection scheme,
 * linear solver, and steady relaxation, as v2606's buoyantCavity and hotRoom and 12's
 * fluid/buoyantCavity and hotRoom have them.
 */
class EnergyModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("energy"); }
  QList<Issue> contribute(const ModuleContext &context) const override;
};

#endif // !ENERGYMODULE_H
