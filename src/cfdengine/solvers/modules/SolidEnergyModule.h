#ifndef SOLIDENERGYMODULE_H
#define SOLIDENERGYMODULE_H

#include "../IPhysicsModule.h"

/**
 * Heat conduction in a solid region: T, with the solid's properties. Its fields are in catalog/modules.json; its dictionaries are not written yet.
 */
class SolidEnergyModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("solidEnergy"); }
  QList<Issue> contribute(const ModuleContext &) const override {
    return {Issue::notImplemented(QStringLiteral("heat conduction in a solid"))};
  }
};

#endif // !SOLIDENERGYMODULE_H
