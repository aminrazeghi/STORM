#ifndef IPHYSICSMODULE_H
#define IPHYSICSMODULE_H

#include "EffectiveCase.h"
#include "Issue.h"
#include "ModuleContext.h"

#include <QString>

/**
 * IPhysicsModule — one piece of physics a solver composes, such as turbulence or
 * gravity. What it declares (its scope, options, and the fields each option needs) is
 * data in catalog/modules.json; this class only writes its entries into the case's
 * dictionaries: its own properties, and its part of shared files such as fvSchemes and
 * fvSolution. The 0/ files are written for every module by FieldWriter. A module holds
 * no case state: everything comes from the ModuleContext.
 */
class IPhysicsModule {
public:
  virtual ~IPhysicsModule() = default;

  // As in modules.json: "turbulence"
  virtual QString id() const = 0;
  // Checks of the region's settings that the catalog cannot express
  virtual QList<Issue> validate(const EffectiveRegion &) const { return {}; }
  // Adds this module's entries for one region. An error means the files are not usable.
  virtual QList<Issue> contribute(const ModuleContext &context) const = 0;
};

#endif // !IPHYSICSMODULE_H
