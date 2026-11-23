#ifndef GRAVITYMODULE_H
#define GRAVITYMODULE_H

#include "../IPhysicsModule.h"

/**
 * Gravity: constant/g from the option "g" (z is up in Ryujin, so (0 0 -9.81) by
 * default), and p_rgh in place of kinematic p.
 */
class GravityModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("gravity"); }
  QList<Issue> validate(const EffectiveRegion &region) const override;
  QList<Issue> contribute(const ModuleContext &context) const override;
};

#endif // !GRAVITYMODULE_H
