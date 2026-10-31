#ifndef CASEMODEL_H
#define CASEMODEL_H

#include <QJsonObject>
#include <QMap>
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
	// Hash of each file Ryujin generated, by path relative to the case
	QMap<QString, QString> generatedFiles;
	// Imported STL files, relative to the .foam file
	QStringList geometry;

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
