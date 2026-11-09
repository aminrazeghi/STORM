#ifndef MULTIPHASEEULERMODULE_H
#define MULTIPHASEEULERMODULE_H

#include "../IPhysicsModule.h"

/**
 * Interpenetrating phases, each with its own velocity and temperature. Its fields are in catalog/modules.json; its dictionaries are not written yet.
 */
class MultiphaseEulerModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("multiphaseEuler"); }
  QList<Issue> contribute(const ModuleContext &) const override {
    return {Issue::notImplemented(QStringLiteral("Euler-Euler phases (per-phase fields and interphase models)"))};
  }
};

#endif // !MULTIPHASEEULERMODULE_H
