#ifndef ENERGYMODULE_H
#define ENERGYMODULE_H

#include "../IPhysicsModule.h"

/**
 * The energy equation of a fluid: T, and alphat with a turbulence model. Its fields are in catalog/modules.json; its dictionaries are not written yet.
 */
class EnergyModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("energy"); }
  QList<Issue> contribute(const ModuleContext &) const override {
    return {Issue::notImplemented(QStringLiteral("the energy equation (thermophysical transport)"))};
  }
};

#endif // !ENERGYMODULE_H
