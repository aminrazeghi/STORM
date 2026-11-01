#ifndef DICTRENDERER_H
#define DICTRENDERER_H

#include "CaseModel.h"

#include <QByteArray>
#include <QStringList>

/**
 * Renders OpenFOAM dictionaries from inja templates. Nothing here touches the
 * disk; CaseWriter does that.
 */
QByteArray renderBlockMeshDict(const BlockMeshSettings &settings);

// surfaces are names in constant/triSurface, without ".stl": each becomes a patch
QByteArray renderSnappyHexMeshDict(const SnappySettings &settings, const BlockMeshSettings &domain,
                                   const QStringList &surfaces, SnappyStage stage = SnappyStage::All);
QByteArray renderSurfaceFeatureExtractDict(const QStringList &surfaces);
// Splits the domain into this many pieces, cutting its longest sides first
// For surfacePatch: splits a surface in constant/triSurface where its faces meet at
// more than this many degrees
QByteArray renderSurfacePatchDict(const QString &surfaceFile, double featureAngle);
QByteArray renderDecomposeParDict(int processors, const BlockMeshSettings &domain);

// The minimum blockMesh and checkMesh need in order to start. Phase 3 replaces
// these with dictionaries configured for the solver.
QByteArray renderDefaultControlDict(const QString &solver);
QByteArray renderDefaultFvSchemes();
QByteArray renderDefaultFvSolution();

#endif // !DICTRENDERER_H
