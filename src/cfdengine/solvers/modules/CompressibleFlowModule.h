#ifndef COMPRESSIBLEFLOWMODULE_H
#define COMPRESSIBLEFLOWMODULE_H

#include "../IPhysicsModule.h"

/**
 * Variable-density flow: U, p, and T, with the thermophysical properties of the region's material. Its fields are in catalog/modules.json; its dictionaries are not written yet.
 */
class CompressibleFlowModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("compressibleFlow"); }
  QList<Issue> contribute(const ModuleContext &) const override {
    return {Issue::notImplemented(QStringLiteral("compressible flow (thermophysical properties)"))};
  }
};

#endif // !COMPRESSIBLEFLOWMODULE_H
