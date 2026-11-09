#ifndef NUMERICSOVERRIDES_H
#define NUMERICSOVERRIDES_H

#include "DictBuilder.h"
#include "EffectiveCase.h"

#include <QJsonValue>
#include <QString>
#include <QStringList>

class ICaseLayout;

/**
 * NumericsOverrides — the user's changes to the numerics a solver generates, kept as
 * values at regions/<r>/numerics/<file>/<dictionary path>/<key>, such as
 * regions/fluid/numerics/fvSchemes/divSchemes/div(phi,U) = "Gauss upwind" or
 * .../fvSolution/relaxationFactors/equations/U = 0.7. A null value removes the entry.
 *
 * <file> is fvSchemes or fvSolution, placed by the layout. An override applies only
 * where its dictionary exists in what the solver generated, and, in a dictionary of
 * terms or fields (divSchemes, solvers, residualControl, relaxation), only to an entry
 * the solver wrote; elsewhere it is dormant, kept until a solver (or model) that has
 * it is chosen again.
 */
namespace NumericsOverrides {

// The files overrides may name
QStringList files();
// The path below numerics/: "<file>/<dict path…>/<key>"
QString path(const QString &file, const QStringList &dictionaries, const QString &key);

// Applies the region's overrides to the files generated so far; returns the paths
// (below numerics/) that did not apply
QStringList apply(const EffectiveRegion &region, const ICaseLayout &layout, DictBuilder &builder);

// A value as a dictionary entry's text: numbers as OpenFOAM writes them, true/false
// as yes/no
QString entryText(const QJsonValue &value);

} // namespace NumericsOverrides

#endif // !NUMERICSOVERRIDES_H
