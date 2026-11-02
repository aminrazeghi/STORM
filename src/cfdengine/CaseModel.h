#ifndef CASEMODEL_H
#define CASEMODEL_H

#include "solvers/Region.h"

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

	int patchLayers(const QString &patch, bool wall) const;
	int patchLevelMin(const QString &patch) const;
	int patchLevelMax(const QString &patch) const;
	std::array<double, 3> effectiveLocation(const BlockMeshSettings &domain) const;
	// Empty if a valid snappyHexMeshDict can be generated
	QString validationError(const BlockMeshSettings &domain) const;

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

	bool exists() const { return !file.isEmpty(); }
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
 * CaseModel — typed simulation settings saved in the .foam project file.
 * Later phases add the mesh, physics, and boundary settings here.
 */
struct CaseModel {
	QString solver;
	// The OpenFOAM case, relative to the .foam file. Empty for projects saved
	// before cases were tracked.
	QString caseDirectory;
	BlockMeshSettings blockMesh;
	ImportedMesh importedMesh;
	SnappySettings snappy;
	// How the mesh in the case was last generated: "blockMesh" or "snappyHexMesh"
	QString meshMethod;
	// Hash of each file Ryujin generated, by path relative to the case
	QMap<QString, QString> generatedFiles;
	// Imported STL files, relative to the .foam file
	QStringList geometry;
	// By STL, under the file's base name
	QMap<QString, QVector<StlPatch>> stlPatches;
	// Always at least one: a normal case is one fluid region; conjugate heat transfer
	// has fluid and solid ones. Saved under "physics".
	QVector<Region> regions{Region()};
	// The run's settings, each optional: "endTime", "deltaT", "writeInterval",
	// "processors" (above 1 decomposes the case), and "initializeFlow" (potentialFoam first)
	QVariantMap runControls;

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
