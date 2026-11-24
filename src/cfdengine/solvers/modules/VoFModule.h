#ifndef VOFMODULE_H
#define VOFMODULE_H

#include "../IPhysicsModule.h"

/**
 * Immiscible phases with interfaces (volume of fluid): the phases of the region's
 * "phases" collection with their materials, each pair's surface tension, and the phase
 * fractions' MULES controls. Two phases (interFoam) solve the first's fraction, as damBreak
 * has it in each fork; where every phase has a fraction field (multiphaseInterFoam), each
 * is solved, as damBreak4phase has it.
 */
class VoFModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("vof"); }
  QList<Issue> validate(const EffectiveRegion &region) const override;
  QList<Issue> contribute(const ModuleContext &context) const override;
};

#endif // !VOFMODULE_H
