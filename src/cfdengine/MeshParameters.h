#ifndef MESHPARAMETERS_H
#define MESHPARAMETERS_H

#include "CaseModel.h"
#include "solvers/scope/Expression.h"

#include <QByteArray>
#include <QJsonValue>
#include <QString>

#include <functional>

/**
 * MeshParameters — meshing's settings given by expressions of the project's parameters.
 *
 * Meshing's settings are the project's own structures (BlockMeshSettings, SnappySettings,
 * CfMeshSettings), not the physics' ValueStore, so their expressions, kept with the
 * others, have keys "mesh/<group>#<pointer>": the group's name in the project file and
 * where the number is in its JSON there, "mesh/blockMesh#max/0". The structures hold the
 * numbers, which everything else reads; resolve() works them out again.
 */
namespace MeshParameters {

// Whether any meshing setting is given by an expression
bool any(const CaseModel &model);
// The number a key is of; a location still automatic, or a patch's levels while it
// follows the project's, has none
QJsonValue number(const CaseModel &model, const QString &key);
// Sets it, an automatic location or the project's levels made its own first
void setNumber(CaseModel &model, const QString &key, double value);
// Works the expressions out again into the settings; true if a setting changed
bool resolve(CaseModel &model);
// After a setting was edited: an expression whose number is another now is dropped, and one
// whose item moved in its list, or was renamed, follows it. True if an expression changed.
bool follow(CaseModel &model, const CaseModel &before);
// Drops the expressions whose numbers are not the settings', as after an undo; true if any
bool reconcile(CaseModel &model);
// Why an expression of a group ("blockMesh", "snappyHexMesh", "cfMesh") has no value, or empty
QString problem(const CaseModel &model, const QString &group);
// The unit of a key's setting, "m" or "°", or empty for a count or a ratio
QString unit(const QString &key);
// Where an expression's units are other than the setting's
QString unitWarning(const CaseModel &model, const QString &key);

// A dictionary render makes of the settings, those given by expressions written as
// references to the parameters (ParameterReferences), which it then includes
QByteArray referring(const CaseModel &model, const std::function<QByteArray(const CaseModel &)> &render, Expression::Syntax syntax);

} // namespace MeshParameters

#endif // !MESHPARAMETERS_H
