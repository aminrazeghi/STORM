#ifndef INCOMPRESSIBLEFLOWMODULE_H
#define INCOMPRESSIBLEFLOWMODULE_H

#include "../IPhysicsModule.h"

/**
 * Constant-density flow: U and kinematic p (fields.json), and the kinematic viscosity of the
 * region's material in the fork's transport or physical properties. A region with phases
 * has no material of its own: VoF writes each phase's.
 */
class IncompressibleFlowModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("incompressibleFlow"); }
  QList<Issue> contribute(const ModuleContext &context) const override;
};

#endif // !INCOMPRESSIBLEFLOWMODULE_H
