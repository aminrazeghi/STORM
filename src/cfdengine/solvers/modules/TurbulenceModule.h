#ifndef TURBULENCEMODULE_H
#define TURBULENCEMODULE_H

#include "../IPhysicsModule.h"

/**
 * Turbulence modelling, chosen at run time: the option "model" is laminar, kEpsilon,
 * kOmegaSST (the default), SpalartAllmaras, or Smagorinsky (LES), each with the fields
 * modules.json lists. Writes the momentum transport dictionary and its fields' schemes
 * and solvers.
 */
class TurbulenceModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("turbulence"); }
  QList<Issue> contribute(const ModuleContext &context) const override;
};

#endif // !TURBULENCEMODULE_H
