#ifndef DICTRENDERER_H
#define DICTRENDERER_H

#include "CaseModel.h"

#include <QByteArray>

/**
 * Renders OpenFOAM dictionaries from inja templates. Nothing here touches the
 * disk; CaseWriter does that.
 */
QByteArray renderBlockMeshDict(const BlockMeshSettings &settings);

// The minimum blockMesh and checkMesh need in order to start. Phase 3 replaces
// these with dictionaries configured for the solver.
QByteArray renderDefaultControlDict(const QString &solver);
QByteArray renderDefaultFvSchemes();
QByteArray renderDefaultFvSolution();

#endif // !DICTRENDERER_H
