#ifndef DICTRENDERER_H
#define DICTRENDERER_H

#include "CaseModel.h"
#include "solvers/DictBuilder.h"

#include <QByteArray>
#include <QStringList>

#include <array>

/**
 * Renders OpenFOAM dictionaries from inja templates. Nothing here touches the
 * disk; CaseWriter does that.
 */
QByteArray renderBlockMeshDict(const BlockMeshSettings &settings);

// surfaces are names in constant/triSurface, without ".stl". Each solid becomes a
// patch: surface_solid and a wall, unless it is in patches, by surface, which gives
// it that name and type.
QByteArray renderSnappyHexMeshDict(const SnappySettings &settings, const BlockMeshSettings &domain,
                                   const QStringList &surfaces, SnappyStage stage = SnappyStage::All,
                                   const QMap<QString, QVector<StlPatch>> &patches = {});
QByteArray renderSurfaceFeatureExtractDict(const SnappySettings &settings, const QStringList &surfaces);
// Splits the domain into this many pieces, cutting its longest sides first
// For surfacePatch: splits a surface in constant/triSurface where its faces meet at
// more than this many degrees
QByteArray renderSurfacePatchDict(const QString &surfaceFile, double featureAngle);
/** surfaceSubset's dictionary selecting the triangles whose centres are in the box;
 *  inverted, those outside it. */
QByteArray renderSurfaceSubsetDict(const std::array<double, 3> &min, const std::array<double, 3> &max, bool invert);
// cfMesh's system/meshDict for the settings, reading surfaceFile (relative to the case).
// The cell sizes are the resolved ones, in metres: the settings' zero (automatic) is
// not written here.
QByteArray renderCfMeshDict(const CfMeshSettings &settings, const QString &surfaceFile, double maxCellSize,
                            double boundaryCellSize);
QByteArray renderDecomposeParDict(int processors, const BlockMeshSettings &domain);
// createPatch's dictionary for one region (system/<region>/createPatchDict): each merge's
// patches moved into its patch, of the type given for it (an existing patch keeps its own)
QByteArray renderCreatePatchDict(const QString &region, const QVector<PatchMerge> &merges, const QMap<QString, QString> &types);

// The minimum blockMesh and checkMesh need in order to start. Phase 3 replaces
// these with dictionaries configured for the solver.
// Meshing's controlDict, with the project's write settings (WriteSettings::controlDictLines);
// without them, as meshing wrote it before it had them
QByteArray renderDefaultControlDict(const QString &solver, const QString &writeEntries = QString());
QByteArray renderDefaultFvSchemes();
QByteArray renderDefaultFvSolution();

// One file of a DictBuilder, with its FoamFile header: entries aligned as OpenFOAM's
// own files are, and a blank line around each top-level sub-dictionary
QByteArray renderFoamDictionary(const DictFile &file);

#endif // !DICTRENDERER_H
