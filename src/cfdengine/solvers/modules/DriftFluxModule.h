#ifndef DRIFTFLUXMODULE_H
#define DRIFTFLUXMODULE_H

#include "../IPhysicsModule.h"

/**
 * A mixture whose dispersed phase slips relative to it. Its fields are in catalog/modules.json; its dictionaries are not written yet.
 */
class DriftFluxModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("driftFlux"); }
  QList<Issue> contribute(const ModuleContext &) const override {
    return {Issue::notImplemented(QStringLiteral("drift-flux mixtures (relative velocity and mixture viscosity)"))};
  }
};

#endif // !DRIFTFLUXMODULE_H
