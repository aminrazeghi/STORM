#ifndef FIELDFILE_H
#define FIELDFILE_H

#include "../DictBuilder.h"
#include "../IPhysicsModule.h"

#include <functional>

/**
 * Helpers modules share for writing into a case.
 */

// A file of this region: "constant/g" for the only region, "constant/heater/g" for
// one of several
QString regionFile(const CaseModel &model, const Region &region, const QString &path);

// Writes the region's 0/<field>: dimensions, internalField, and each patch's condition
// from condition(). An empty patch is always "empty".
void writeField(DictBuilder &builder, const CaseModel &model, const Region &region, const FieldSpec &field,
                const QString &internalValue,
                const std::function<void(DictNode &condition, const BoundaryPatch &patch)> &condition);

// Whether the solver family made this a steady case, in fvSchemes' ddtSchemes
bool isSteadyCase(const DictBuilder &builder, const CaseModel &model, const Region &region);

// A convection scheme, bounded in a steady case as OpenFOAM's tutorials have it
QString convectionScheme(bool steady, const QString &scheme);

// The fvSolution solver entry for this key, such as p or "(k|epsilon)"
DictNode &linearSolver(DictBuilder &builder, const CaseModel &model, const Region &region, const QString &key);

// Whether a patch fixes the pressure, as an outlet does; otherwise the case needs a
// pressure reference
bool hasFixedPressure(const Region &region);

#endif // !FIELDFILE_H
