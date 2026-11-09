#ifndef VOFMODULE_H
#define VOFMODULE_H

#include "../IPhysicsModule.h"

/**
 * Two immiscible phases with an interface (volume of fluid): the phases of the region's
 * "phases" collection with their materials, the surface tension of their pair, and the
 * phase fraction's MULES solver, as damBreak has them in each fork.
 */
class VoFModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("vof"); }
  QList<Issue> contribute(const ModuleContext &context) const override;
};

#endif // !VOFMODULE_H
