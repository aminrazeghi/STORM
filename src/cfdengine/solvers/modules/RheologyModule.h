#ifndef RHEOLOGYMODULE_H
#define RHEOLOGYMODULE_H

#include "../IPhysicsModule.h"

/**
 * The viscosity model: Newtonian, the only one written yet, names the constant-viscosity
 * model in the region's transport properties.
 */
class RheologyModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("rheology"); }
  QList<Issue> contribute(const ModuleContext &context) const override;
};

#endif // !RHEOLOGYMODULE_H
