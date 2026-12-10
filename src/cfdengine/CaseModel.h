#ifndef CASEMODEL_H
#define CASEMODEL_H

#include "solvers/scope/CaseSetup.h"

#include <QJsonObject>
#include <QMap>
#include <QVariantMap>
#include <QString>
#include <QStringList>
#include <QVector>

#include <array>

/**
 * BlockMeshSettings — one rectangular block: the background mesh's domain.
 */
struct BlockMeshSettings {
	bool hasDomain = false;
	std::array<double, 3> min{};
	std::array<double, 3> max{};
	std::array<int, 3> cells{};
	std::array<double, 3> grading{1, 1, 1};
	// Space autosizing adds beyond the geometry on each side, as a percentage of
	// the geometry's size along that axis
	int autosizePercent = 10;
	// Patch of each side, in the order xMin, xMax, yMin, yMax, zMin, zMax. Sides
	// with the same name form one patch.
	std::array<QString, 6> patches = defaultPatchNames();

	static std::array<QString, 6> defaultPatchNames();

	// Sets the domain around geometry bounds {xMin, xMax, yMin, yMax, zMin, zMax}.
	// Cell counts already chosen are kept; otherwise they give roughly cubic cells.
	void fitToBounds(const std::array<double, 6> &bounds);
	// Empty if a valid blockMeshDict can be generated
	QString validationError() const;
	// Coordinates of the cell divisions along an axis, including both ends, where
	// blockMesh's simpleGrading puts them: grading is last cell size / first
	QVector<double> segmentPositions(int axis) const;

	QJsonObject toJson() const;
	static BlockMeshSettings fromJson(const QJsonObject &obj);
};

// What one run of snappyHexMesh does
enum class SnappyStage { All, Castellate, Snap, Layers };

/**
 * SnappySettings — a constrained set of snappyHexMesh's options. The block in
 * BlockMeshSettings is its background mesh.
 */
// What one patch does differently from the project's refinement and layers
struct PatchMeshSettings {
	bool refine = false;
	int levelMin = 2;
	int levelMax = 2;
	// Below 0, follows the project: the layers count on a wall, none elsewhere
	int layers = -1;
};

/**
 * PatchMerge — patches of one region of a split mesh merged into one (createPatch), as
 * snappyHexMesh leaves a few faces under another geometry's patch names where surfaces
 * nearly touch. Kept with the project, so each new split merges them again.
 */
struct PatchMerge {
	QString region;
	QString into = QStringLiteral("walls");
	QStringList patches;

	bool operator==(const PatchMerge &other) const {
		return region == other.region && into == other.into && patches == other.patches;
	}
};

/**
 * MeshRegion — one region of a multi-region mesh (conjugate heat transfer): the cells
 * snappyHexMesh reaches from its point, a cellZone of its name, split off into a region
 * of its own by splitMeshRegions. A geometry's region (geometry: an STL's or CAD item's
 * id) is what that item encloses, its point found inside it until set by hand.
 */
struct MeshRegion {
	QString name;
	// "fluid" or "solid"
	QString type = QStringLiteral("fluid");
	bool hasLocation = false;
	std::array<double, 3> location{};
	QString geometry;

	bool operator==(const MeshRegion &other) const {
		return name == other.name && type == other.type && hasLocation == other.hasLocation &&
		       (!hasLocation || location == other.location) && geometry == other.geometry;
	}
	static QStringList types() { return {QStringLiteral("fluid"), QStringLiteral("solid")}; }
};

struct SnappySettings {
	// The point in the region to keep. Until set, a point near the domain's minimum
	// corner: outside the geometry, for an external flow.
	bool hasLocation = false;
	std::array<double, 3> location{};
	int surfaceLevelMin = 2;
	int surfaceLevelMax = 2;
	int cellsBetweenLevels = 3;
	// surfaceFeatureExtract before snappyHexMesh, whose edges it then refines and snaps
	// to. Without it, snappyHexMesh finds edges by itself while snapping.
	bool extractFeatures = true;
	double featureAngle = 150;
	int featureLevel = 2;
	bool featureOpenEdges = true;
	bool featureNonManifoldEdges = false;
	// A connected feature shorter than this, or with fewer edges, is dropped
	double featureMinLength = 0;
	int featureMinEdges = 0;
	// One optional box refined throughout
	bool hasRegion = false;
	std::array<double, 3> regionMin{};
	std::array<double, 3> regionMax{};
	int regionLevel = 1;
	bool addLayers = false;
	int layers = 3;
	double expansionRatio = 1.2;
	// Relative to the cell size next to the layers
	double finalLayerThickness = 0.5;
	double minThickness = 0.1;
	// Above 1, snappyHexMesh runs on this many MPI processes
	int processors = 1;
	// Whether a parallel run's mesh is put back together in constant/polyMesh, or
	// stays in processor*/
	bool reconstruct = true;
	// Whether the panel offers each step on its own instead of one run
	bool separateSteps = false;
	// By patch name; an STL with no named patches goes by its surface name
	QMap<QString, PatchMeshSettings> patchMesh;
	// Multi-region meshing: with any region here, the location in mesh is the default
	// region's point (defaultRegion, of defaultRegionType, meshed unless
	// defaultRegionKept is off), and each region's point makes a region of its own
	// (locationsInMesh), which splitMeshRegions then splits off
	QVector<MeshRegion> regions;
	QString defaultRegion = QStringLiteral("fluid");
	QString defaultRegionType = QStringLiteral("fluid");
	bool defaultRegionKept = true;
	// After each split: merges chosen by hand, and every wall patch of fewer faces than
	// smallWallFaces (and no condition of its own) merged into its region's walls
	QVector<PatchMerge> patchMerges;
	bool mergeSmallWalls = false;
	int smallWallFaces = 100;

	bool multiRegion() const { return !regions.isEmpty(); }
	// Every region meshed, the default first while kept, each with its point; a region
	// without a point is left out (validationError says so)
	QVector<MeshRegion> meshedRegions(const BlockMeshSettings &domain) const;
	// The region of a geometry, or nullptr
	const MeshRegion *regionOf(const QString &geometry) const;

	// A patch's own count, else the project's on a wall while every wall has layers
	int patchLayers(const QString &patch, bool wall) const;
	// Whether any layers are asked for: on every wall, or on a patch of its own
	bool usesLayers() const;
	int patchLevelMin(const QString &patch) const;
	int patchLevelMax(const QString &patch) const;
	std::array<double, 3> effectiveLocation(const BlockMeshSettings &domain) const;
	// Empty if a valid snappyHexMeshDict can be generated
	QString validationError(const BlockMeshSettings &domain) const;
	// The refinement box as a Selector of the shared type (selectors.schema.json), or
	// an empty object without one; setting a box selector turns the region on
	QJsonObject regionSelector() const;
	bool setRegionSelector(const QJsonObject &selector);

	QJsonObject toJson() const;
	static SnappySettings fromJson(const QJsonObject &obj);
};

/**
 * ImportedMesh — a mesh converted into the case instead of generated there. The
 * case holds the mesh, so this only records where it came from.
 */
struct ImportedMesh {
	// Name of the source file; empty if the mesh was not imported
	QString file;
	double scale = 1;
	// Its format, a MeshImport id; projects from before other formats imported Fluent's
	QString format = QStringLiteral("fluent");

	bool exists() const { return !file.isEmpty(); }
};

/**
 * One zone of cfMesh's refinement: a patch or facet subset (localRefinement), or a
 * surface or edge file (surfaceMeshRefinement, edgeMeshRefinement). Its size is a
 * cell size or a number of levels above maxCellSize, exactly one of them.
 */
struct CfMeshRefinement {
	QString name;
	// surfaceFile or edgeFile, relative to the case; empty for a patch
	QString file;
	double cellSize = 0;
	int additionalLevels = 0;
	// 0 for none: the refinement is only inside the zone
	double refinementThickness = 0;
};

/**
 * One object refinement inside the volume. Its type decides which of the shape
 * fields are written: box (centre, lengths), sphere (centre, radius), cone (p0, p1,
 * radius0, radius1), hollowCone (p0, p1, the inner and outer radii), or line (p0, p1).
 */
struct CfMeshObject {
	QString name;
	QString type = QStringLiteral("sphere");
	double cellSize = 0;
	int additionalLevels = 0;
	double refinementThickness = 0;
	std::array<double, 3> centre{};
	std::array<double, 3> lengths{1, 1, 1};
	std::array<double, 3> p0{};
	std::array<double, 3> p1{};
	double radius = 1;
	double radius0 = 1;
	double radius1 = 1;
	double radius0Inner = 0;
	double radius0Outer = 1;
	double radius1Inner = 0;
	double radius1Outer = 1;
};

/**
 * One anisotropic source: a box, or a plane with cells stretched on its positive side.
 */
struct CfMeshAnisotropic {
	QString name;
	QString type = QStringLiteral("box");
	// box
	std::array<double, 3> centre{};
	std::array<double, 3> lengths{1, 1, 1};
	std::array<double, 3> scales{1, 1, 1};
	// plane
	std::array<double, 3> origin{};
	std::array<double, 3> normal{0, 0, 1};
	double scalingDistance = 1;
	double scalingFactor = 1;
};

// The boundary layers of one patch. Negative or zero values follow the global ones.
struct CfMeshPatchLayers {
	QString patch;
	int nLayers = -1;
	double thicknessRatio = 0;
	double maxFirstLayerThickness = 0;
	bool allowDiscontinuity = false;
};

/**
 * CfMeshLayers — cfMesh's boundaryLayers. The global layers are 5, growing by 1.1 each,
 * and the first is at most half the size at the surface unless set; 0 for the
 * first layer is that automatic size, not no limit.
 */
struct CfMeshLayers {
	// Off by default: no boundaryLayers in the meshDict, whatever the values below
	bool enabled = false;
	int nLayers = 5;
	double thicknessRatio = 1.1;
	double maxFirstLayerThickness = 0;
	// Layers only on the patches below: the global count is written as 0, and the patches
	// are written. Otherwise the global count is on every wall and the patches are not used.
	bool patchesOnly = false;
	QVector<CfMeshPatchLayers> patches;
	bool optimise = false;
	bool untangle = true;
	// optimisationParameters, used with optimise
	bool reCalculateNormals = true;
	int nSmoothNormals = 0;
	int maxNumIterations = 0;
	double featureSizeFactor = 0;
	double relThicknessTol = 0;
};

// One patch renamed, and its new type; an empty field keeps the current one
struct CfMeshRename {
	QString patch;
	QString newName;
	QString type;
};

// renameBoundary: the names and types of all other patches, and the patches renamed
struct CfMeshRenaming {
	QString defaultName;
	QString defaultType;
	QVector<CfMeshRename> patches;
};

/**
 * CfMeshSettings — everything STORM writes to cfMesh's system/meshDict, and the
 * options of improveMeshQuality and surfaceFeatureEdges. cfMesh has no block: its
 * cells fill the surfaces' bounds, so it shares nothing with BlockMeshSettings or
 * SnappySettings.
 */
struct CfMeshSettings {
	// cartesianMesh, tetMesh, or pMesh: each reads the same meshDict
	QString method = QStringLiteral("cartesianMesh");
	// The largest cell. 0 is automatic: a twentieth of the largest STL extent.
	double maxCellSize = 0;
	// The cell size at the surface. 0 is automatic: half the largest cell.
	double boundaryCellSize = 0;
	// Distance from the surface at which boundaryCellSize applies; 0 is off
	double boundaryCellSizeRefinementThickness = 0;
	// The smallest cell of automatic refinement; 0 is off
	double minCellSize = 0;
	bool keepCellsIntersectingBoundary = false;
	bool checkForGluedMesh = false;
	bool enforceGeometryConstraints = false;
	// cartesianMesh only
	bool decomposePolyhedra = false;

	QVector<CfMeshRefinement> localRefinement;
	// The older forms of a patch or subset's cell size, which cfMesh still reads: only
	// their cellSize is used
	QVector<CfMeshRefinement> patchCellSize;
	QVector<CfMeshRefinement> subsetCellSize;
	QVector<CfMeshObject> objectRefinements;
	QVector<CfMeshRefinement> surfaceRefinements;
	QVector<CfMeshRefinement> edgeRefinements;
	CfMeshLayers layers;
	QVector<CfMeshAnisotropic> anisotropicSources;
	// Patches or subsets whose cells are kept or removed, when the boundary's are kept
	QStringList keepCellsIntersectingPatches;
	QStringList removeCellsIntersectingPatches;
	CfMeshRenaming renaming;

	// workflowControls: where to stop, empty for none; and whether to restart from the
	// mesh saved at the last step
	QString stopAfter;
	bool restartFromLatestStep = false;

	// meshQualitySettings: the limits a mesh is checked against, by cfMesh's keyword.
	// Absent keys keep cfMesh's defaults.
	QMap<QString, double> qualityLimits;

	// improveMeshQuality's options, run on the mesh on disk
	int improveLoops = 10;
	int improveIterations = 50;
	int improveSurfaceIterations = 2;
	double improveQualityThreshold = 0.1;
	// Empty for none, which improveMeshQuality takes as its default
	QString constrainedCellsSet;

	// surfaceFeatureEdges' -angle, in degrees, for the feature edges shown
	double featureAngle = 30;

	QJsonObject toJson() const;
	static CfMeshSettings fromJson(const QJsonObject &obj);
	// Empty if a meshDict can be generated from these settings
	QString validationError() const;

	// The methods the mesh can be made with, and the points workflowControls can stop at
	static QStringList methods();
	static QStringList stopPoints();
	static QStringList objectTypes();
	static QStringList anisotropicTypes();
	// The types a renamed patch can take
	static QStringList renameTypes();
	// The keywords of meshQualitySettings, each with a limit
	static QStringList qualityKeywords();
};

/**
 * StlPatch — parts of an STL named as one boundary. geometry/ keeps the parts, and
 * the STL in constant/triSurface has them as one solid of this name.
 */
struct StlPatch {
	QString name;
	// What the name says it is: "wall", "inlet", "outlet", "symmetry", or "patch"
	QString type;
	QStringList parts;
	// What is left of the STL once the others have taken their parts. Kept up to date
	// by MeshWorkflow, as the STL must stay closed.
	bool rest = false;

	bool operator==(const StlPatch &other) const {
		return name == other.name && type == other.type && parts == other.parts && rest == other.rest;
	}

	// Each type a patch can be set to
	static QStringList types();
	static QString typeFromName(const QString &name);
	// The type in the mesh's boundary file, where inlets and outlets are plain patches
	QString foamType() const;
};

/**
 * CadItem — a CAD file in the project, kept as it is: a STEP part as imported, or a fluid
 * domain extracted from one with fluidx. Meshing needs an STL, so each one meshed is turned
 * into geometry/<id>.stl when the Meshing tab opens; the STEP stays, for extracting again.
 */
struct CadItem {
	// The file's base name, and the id of the STL it becomes
	QString id;
	// Relative to the project file: geometry/<id>.step
	QString file;
	// "part" (imported) or "fluid" (extracted from the part `source`)
	QString kind = QStringLiteral("part");
	QString source;
	// A fluid's ports, the faces where it meets its openings, a STEP file each
	// (geometry/<id>_ports/<port>.step); each becomes a patch of its file's base name
	QStringList ports;
	// Whether it is turned into an STL and meshed: a part whose fluid is extracted is not
	bool meshed = true;
	// A point inside a fluid, in metres, for snappyHexMesh's location in mesh
	bool hasLocation = false;
	std::array<double, 3> location{};
	// The STL it became, relative to the project file, and the hash of its files then
	QString stl;
	QString convertedHash;
	// fluidx's job for a fluid (its settings, openings left open, plugs, bodies left
	// out, regions kept), to open the Fluid Domain section as it was
	QJsonObject job;
	// The program its STEP file came from, as the file's header said when it was imported
	// (CadOrientation), and how the project's copy was turned from the file imported so that
	// its up is STORM's +z: identity if it was not
	QString madeIn;
	std::array<double, 9> turn{1, 0, 0, 0, 1, 0, 0, 0, 1};

	bool isFluid() const { return kind == QLatin1String("fluid"); }
	QJsonObject toJson() const;
	static CadItem fromJson(const QJsonObject &obj);
	bool operator==(const CadItem &other) const { return toJson() == other.toJson(); }
};

/** The way the Meshing tab makes a mesh, which decides the tools it shows. None is
 *  for no project; a project always has one of the others. */
enum class MeshingMethod { None, SnappyHexMesh, CfMesh };

/** "snappyHexMesh", "cfMesh", or "" for None, as saved in the project file. */
QString meshingMethodId(MeshingMethod method);
/** None for anything it does not know. */
MeshingMethod meshingMethodFromId(const QString &id);

/**
 * CaseModel — typed simulation settings saved in the .storm project file.
 * Later phases add the mesh, physics, and boundary settings here.
 */
struct CaseModel {
	QString solver;
	// The OpenFOAM case, relative to the project file. Empty for projects saved
	// before cases were tracked.
	QString caseDirectory;
	BlockMeshSettings blockMesh;
	ImportedMesh importedMesh;
	SnappySettings snappy;
	CfMeshSettings cfMesh;
	// How the mesh in the case was last generated: "blockMesh", "snappyHexMesh", or "cfMesh"
	QString meshMethod;
	// The method the Meshing tab is set to, whatever made the mesh in the case. A
	// project from before it was saved starts with the one that made its mesh.
	MeshingMethod meshingMethod = MeshingMethod::SnappyHexMesh;
	// Whether renumberMesh orders the cells of every mesh made, for any method, before
	// it is checked; saved only when on
	bool renumberMesh = false;
	// Hash of each file STORM generated, by path relative to the case
	QMap<QString, QString> generatedFiles;
	// Imported STL files, relative to the project file
	QStringList geometry;
	// STLs left out of meshing and the physics, by base name; saved only when any is
	QStringList suppressed;
	// By STL, under the file's base name
	QMap<QString, QVector<StlPatch>> stlPatches;
	// STEP parts and fluid domains, kept as CAD until meshed
	QVector<CadItem> cad;
	// The physics: the scope tree (always at least one region; a normal case is one
	// fluid region), every setting by its scope path, dormant ones included, the user's
	// materials, and the run steps' state. Saved as "physics", format 2.
	CaseSetup setup;

	// Only writes this model's keys, so obj keeps anything else it holds
	void writeTo(QJsonObject &obj) const;
	static CaseModel fromJson(const QJsonObject &obj);
};

/**
 * Creates a standard OpenFOAM case skeleton: 0/, constant/, system/, logs/, and
 * the empty case.foam marker read by vtkOpenFOAMReader and ParaView. Existing
 * content is left alone. Returns false and sets error on failure.
 */
bool createCaseSkeleton(const QString &caseDirectory, QString *error);

#endif // !CASEMODEL_H
