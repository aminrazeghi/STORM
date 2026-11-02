#ifndef MODULEFACTORY_H
#define MODULEFACTORY_H

#include "IPhysicsModule.h"

#include <memory>

/**
 * Creates the physics module of a solvers.json id. A plugin adding modules would
 * extend this list (see ISolverPlugin in README.md).
 */
std::unique_ptr<IPhysicsModule> createPhysicsModule(const QString &id);
QStringList physicsModuleIds();

#endif // !MODULEFACTORY_H
