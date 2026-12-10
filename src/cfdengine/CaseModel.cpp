#include "CaseModel.h"
#include "CadOrientation.h"

#include "solvers/Selector.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kCellsAlongLongestSide = 20;

template <typename T> QJsonArray toArray(const std::array<T, 3> &values) {
	return {values[0], values[1], values[2]};
}

template <typename T> void readArray(const QJsonValue &value, std::array<T, 3> &out) {
	const QJsonArray array = value.toArray();
	if (array.size() != 3)
		return;
	for (int i = 0; i < 3; ++i)
		out[i] = static_cast<T>(array[i].toDouble());
}

} // namespace

std::array<QString, 6> BlockMeshSettings::defaultPatchNames() {
	return {QStringLiteral("xMin"), QStringLiteral("xMax"), QStringLiteral("yMin"),
	        QStringLiteral("yMax"), QStringLiteral("zMin"), QStringLiteral("zMax")};
}

void BlockMeshSettings::fitToBounds(const std::array<double, 6> &bounds) {
	hasDomain = true;
	double longest = 0;
	for (int axis = 0; axis < 3; ++axis) {
		const double margin = (bounds[2 * axis + 1] - bounds[2 * axis]) * autosizePercent / 100.0;
		min[axis] = bounds[2 * axis] - margin;
		max[axis] = bounds[2 * axis + 1] + margin;
		longest = std::max(longest, max[axis] - min[axis]);
	}
	if (cells[0] > 0 && cells[1] > 0 && cells[2] > 0)
		return;
	for (int axis = 0; axis < 3; ++axis) {
		const double fraction = longest > 0 ? (max[axis] - min[axis]) / longest : 1.0;
		cells[axis] = std::max(1, static_cast<int>(std::lround(fraction * kCellsAlongLongestSide)));
	}
}

QString BlockMeshSettings::validationError() const {
	const char axes[] = {'x', 'y', 'z'};
	for (int axis = 0; axis < 3; ++axis) {
		const QChar name = QLatin1Char(axes[axis]);
		if (!std::isfinite(min[axis]) || !std::isfinite(max[axis]) || !(max[axis] > min[axis]))
			return QStringLiteral("The domain must have a size in %1: %1Max must be greater than %1Min.").arg(name);
		if (cells[axis] < 1)
			return QStringLiteral("The %1 direction needs at least one division.").arg(name);
		if (!std::isfinite(grading[axis]) || !(grading[axis] > 0))
			return QStringLiteral("Grading in %1 must be greater than zero.").arg(name);
	}
	static const QRegularExpression patchName(QStringLiteral("^[A-Za-z_][A-Za-z0-9_.-]*$"));
	for (const QString &patch : patches) {
		if (!patchName.match(patch).hasMatch())
			return QStringLiteral("\"%1\" cannot name a patch: use letters, digits, _, -, and ., starting with a letter or _.")
			    .arg(patch);
	}
	return {};
}

QVector<double> BlockMeshSettings::segmentPositions(int axis) const {
	const int count = cells[axis];
	const double ratio = count > 1 ? std::pow(grading[axis], 1.0 / (count - 1)) : 1.0;
	QVector<double> offsets{0.0};
	double width = 1.0;
	for (int i = 0; i < count; ++i) {
		offsets.append(offsets.last() + width);
		width *= ratio;
	}
	const double total = offsets.last();
	QVector<double> positions;
	for (const double offset : offsets)
		positions.append(min[axis] + (max[axis] - min[axis]) * offset / total);
	positions.last() = max[axis];
	return positions;
}

QJsonObject BlockMeshSettings::toJson() const {
	QJsonArray patchNames;
	for (const QString &patch : patches)
		patchNames.append(patch);
	return {{QStringLiteral("min"), toArray(min)},
	        {QStringLiteral("max"), toArray(max)},
	        {QStringLiteral("cells"), toArray(cells)},
	        {QStringLiteral("grading"), toArray(grading)},
	        {QStringLiteral("autosizePercent"), autosizePercent},
	        {QStringLiteral("patches"), patchNames}};
}

BlockMeshSettings BlockMeshSettings::fromJson(const QJsonObject &obj) {
	BlockMeshSettings settings;
	settings.hasDomain = true;
	readArray(obj[QStringLiteral("min")], settings.min);
	readArray(obj[QStringLiteral("max")], settings.max);
	readArray(obj[QStringLiteral("cells")], settings.cells);
	readArray(obj[QStringLiteral("grading")], settings.grading);
	settings.autosizePercent = obj[QStringLiteral("autosizePercent")].toInt(settings.autosizePercent);
	const QJsonArray patchNames = obj[QStringLiteral("patches")].toArray();
	if (patchNames.size() == 6) {
		for (int side = 0; side < 6; ++side)
			settings.patches[side] = patchNames[side].toString();
	}
	return settings;
}

std::array<double, 3> SnappySettings::effectiveLocation(const BlockMeshSettings &domain) const {
	if (hasLocation)
		return location;
	// Inside even a 5% autosize margin, and not a round fraction, as a point on a
	// cell face is not usable
	std::array<double, 3> point;
	for (int axis = 0; axis < 3; ++axis)
		point[axis] = domain.min[axis] + 0.0231 * (domain.max[axis] - domain.min[axis]);
	return point;
}

QVector<MeshRegion> SnappySettings::meshedRegions(const BlockMeshSettings &domain) const {
	QVector<MeshRegion> meshed;
	if (!multiRegion())
		return meshed;
	if (defaultRegionKept) {
		MeshRegion first;
		first.name = defaultRegion;
		first.type = defaultRegionType;
		first.hasLocation = true;
		first.location = effectiveLocation(domain);
		meshed << first;
	}
	for (const MeshRegion &region : regions) {
		if (region.hasLocation)
			meshed << region;
	}
	return meshed;
}

const MeshRegion *SnappySettings::regionOf(const QString &geometry) const {
	for (const MeshRegion &region : regions) {
		if (!geometry.isEmpty() && region.geometry == geometry)
			return &region;
	}
	return nullptr;
}

int SnappySettings::patchLayers(const QString &patch, bool wall) const {
	const int own = patchMesh.value(patch).layers;
	return own >= 0 ? own : (wall && addLayers ? layers : 0);
}

bool SnappySettings::usesLayers() const {
	if (addLayers)
		return true;
	for (const PatchMeshSettings &patch : patchMesh)
		if (patch.layers > 0)
			return true;
	return false;
}

int SnappySettings::patchLevelMin(const QString &patch) const {
	return patchMesh.value(patch).refine ? patchMesh.value(patch).levelMin : surfaceLevelMin;
}

int SnappySettings::patchLevelMax(const QString &patch) const {
	return patchMesh.value(patch).refine ? patchMesh.value(patch).levelMax : surfaceLevelMax;
}

QString SnappySettings::validationError(const BlockMeshSettings &domain) const {
	if (surfaceLevelMin < 0 || surfaceLevelMax < surfaceLevelMin || surfaceLevelMax > 10)
		return QStringLiteral("Surface levels must run from a minimum to a maximum at least as large, between 0 and 10.");
	if (extractFeatures) {
		if (featureLevel < 0 || featureLevel > 10)
			return QStringLiteral("The feature level must be between 0 and 10.");
		if (!(featureAngle > 0) || featureAngle > 180)
			return QStringLiteral("The features' included angle must be above 0 and at most 180 degrees.");
		if (!(featureMinLength >= 0) || featureMinEdges < 0)
			return QStringLiteral("The features' minimum length and edges cannot be negative.");
	}
	if (processors < 1)
		return QStringLiteral("snappyHexMesh needs at least one process.");
	if (cellsBetweenLevels < 1)
		return QStringLiteral("There must be at least one cell between levels.");
	const std::array<double, 3> point = effectiveLocation(domain);
	const char axes[] = {'x', 'y', 'z'};
	for (int axis = 0; axis < 3; ++axis) {
		if (!std::isfinite(point[axis]) || point[axis] <= domain.min[axis] || point[axis] >= domain.max[axis])
			return QStringLiteral("The location in mesh must be inside the domain: %1 is outside it.").arg(QLatin1Char(axes[axis]));
		if (hasRegion && !(regionMax[axis] > regionMin[axis]))
			return QStringLiteral("The refinement box must have a size in %1.").arg(QLatin1Char(axes[axis]));
	}
	if (hasRegion && (regionLevel < 1 || regionLevel > 10))
		return QStringLiteral("The refinement box's level must be between 1 and 10.");
	if (multiRegion()) {
		// Names OpenFOAM can read, which become cellZones, region directories, and the
		// interface patches' names (<a>_to_<b>)
		static const QRegularExpression word(QStringLiteral("^[A-Za-z][A-Za-z0-9_]*$"));
		QStringList names;
		QVector<MeshRegion> all = regions;
		if (defaultRegionKept) {
			MeshRegion first;
			first.name = defaultRegion;
			first.type = defaultRegionType;
			first.hasLocation = true;
			first.location = point;
			all.prepend(first);
		}
		for (const MeshRegion &region : all) {
			if (!word.match(region.name).hasMatch() || region.name.contains(QLatin1String("_to_")) || region.name == QLatin1String("none"))
				return QStringLiteral("\"%1\" cannot name a region: use letters, digits, and _, starting with a letter, without _to_.").arg(region.name);
			if (names.contains(region.name))
				return QStringLiteral("Two regions are named %1.").arg(region.name);
			if (!MeshRegion::types().contains(region.type))
				return QStringLiteral("The region %1 must be fluid or solid.").arg(region.name);
			if (!region.hasLocation)
				return QStringLiteral("The region %1 has no point: set one in Location.").arg(region.name);
			for (int axis = 0; axis < 3; ++axis) {
				if (!std::isfinite(region.location[axis]) || region.location[axis] <= domain.min[axis] || region.location[axis] >= domain.max[axis])
					return QStringLiteral("The point of the region %1 must be inside the domain: %2 is outside it.").arg(region.name).arg(QLatin1Char(axes[axis]));
			}
			names << region.name;
		}
		if (names.size() < 2)
			return QStringLiteral("A multi-region mesh needs at least two regions.");
	}
	if (usesLayers()) {
		if (addLayers && layers < 1)
			return QStringLiteral("There must be at least one layer.");
		if (!(expansionRatio >= 1))
			return QStringLiteral("The layers' expansion ratio must be at least 1.");
		if (!(finalLayerThickness > 0) || !(minThickness > 0) || minThickness > finalLayerThickness)
			return QStringLiteral("Layer thicknesses must be above zero, and the minimum no more than the final layer's.");
	}
	return {};
}

namespace {

// The keys are cfMesh's own, so a value can be found in the meshDict by its name
QJsonObject refinementJson(const CfMeshRefinement &refinement) {
	QJsonObject obj{{QStringLiteral("name"), refinement.name},
	                {QStringLiteral("cellSize"), refinement.cellSize},
	                {QStringLiteral("additionalLevels"), refinement.additionalLevels},
	                {QStringLiteral("refinementThickness"), refinement.refinementThickness}};
	if (!refinement.file.isEmpty())
		obj[QStringLiteral("file")] = refinement.file;
	return obj;
}

CfMeshRefinement refinementFrom(const QJsonObject &obj) {
	CfMeshRefinement refinement;
	refinement.name = obj[QStringLiteral("name")].toString();
	refinement.file = obj[QStringLiteral("file")].toString();
	refinement.cellSize = obj[QStringLiteral("cellSize")].toDouble();
	refinement.additionalLevels = obj[QStringLiteral("additionalLevels")].toInt();
	refinement.refinementThickness = obj[QStringLiteral("refinementThickness")].toDouble();
	return refinement;
}

QJsonObject objectJson(const CfMeshObject &object) {
	return QJsonObject{{QStringLiteral("name"), object.name},
	                   {QStringLiteral("type"), object.type},
	                   {QStringLiteral("cellSize"), object.cellSize},
	                   {QStringLiteral("additionalLevels"), object.additionalLevels},
	                   {QStringLiteral("refinementThickness"), object.refinementThickness},
	                   {QStringLiteral("centre"), toArray(object.centre)},
	                   {QStringLiteral("lengths"), toArray(object.lengths)},
	                   {QStringLiteral("p0"), toArray(object.p0)},
	                   {QStringLiteral("p1"), toArray(object.p1)},
	                   {QStringLiteral("radius"), object.radius},
	                   {QStringLiteral("radius0"), object.radius0},
	                   {QStringLiteral("radius1"), object.radius1},
	                   {QStringLiteral("radius0Inner"), object.radius0Inner},
	                   {QStringLiteral("radius0Outer"), object.radius0Outer},
	                   {QStringLiteral("radius1Inner"), object.radius1Inner},
	                   {QStringLiteral("radius1Outer"), object.radius1Outer}};
}

CfMeshObject objectFrom(const QJsonObject &obj) {
	CfMeshObject object;
	object.name = obj[QStringLiteral("name")].toString();
	object.type = obj[QStringLiteral("type")].toString(object.type);
	object.cellSize = obj[QStringLiteral("cellSize")].toDouble();
	object.additionalLevels = obj[QStringLiteral("additionalLevels")].toInt();
	object.refinementThickness = obj[QStringLiteral("refinementThickness")].toDouble();
	readArray(obj[QStringLiteral("centre")], object.centre);
	readArray(obj[QStringLiteral("lengths")], object.lengths);
	readArray(obj[QStringLiteral("p0")], object.p0);
	readArray(obj[QStringLiteral("p1")], object.p1);
	object.radius = obj[QStringLiteral("radius")].toDouble(object.radius);
	object.radius0 = obj[QStringLiteral("radius0")].toDouble(object.radius0);
	object.radius1 = obj[QStringLiteral("radius1")].toDouble(object.radius1);
	object.radius0Inner = obj[QStringLiteral("radius0Inner")].toDouble(object.radius0Inner);
	object.radius0Outer = obj[QStringLiteral("radius0Outer")].toDouble(object.radius0Outer);
	object.radius1Inner = obj[QStringLiteral("radius1Inner")].toDouble(object.radius1Inner);
	object.radius1Outer = obj[QStringLiteral("radius1Outer")].toDouble(object.radius1Outer);
	return object;
}

QJsonObject anisotropicJson(const CfMeshAnisotropic &source) {
	return QJsonObject{{QStringLiteral("name"), source.name},
	                   {QStringLiteral("type"), source.type},
	                   {QStringLiteral("centre"), toArray(source.centre)},
	                   {QStringLiteral("lengths"), toArray(source.lengths)},
	                   {QStringLiteral("scales"), toArray(source.scales)},
	                   {QStringLiteral("origin"), toArray(source.origin)},
	                   {QStringLiteral("normal"), toArray(source.normal)},
	                   {QStringLiteral("scalingDistance"), source.scalingDistance},
	                   {QStringLiteral("scalingFactor"), source.scalingFactor}};
}

CfMeshAnisotropic anisotropicFrom(const QJsonObject &obj) {
	CfMeshAnisotropic source;
	source.name = obj[QStringLiteral("name")].toString();
	source.type = obj[QStringLiteral("type")].toString(source.type);
	readArray(obj[QStringLiteral("centre")], source.centre);
	readArray(obj[QStringLiteral("lengths")], source.lengths);
	readArray(obj[QStringLiteral("scales")], source.scales);
	readArray(obj[QStringLiteral("origin")], source.origin);
	readArray(obj[QStringLiteral("normal")], source.normal);
	source.scalingDistance = obj[QStringLiteral("scalingDistance")].toDouble(source.scalingDistance);
	source.scalingFactor = obj[QStringLiteral("scalingFactor")].toDouble(source.scalingFactor);
	return source;
}

QJsonObject patchLayersJson(const CfMeshPatchLayers &layers) {
	return QJsonObject{{QStringLiteral("patch"), layers.patch},
	                   {QStringLiteral("nLayers"), layers.nLayers},
	                   {QStringLiteral("thicknessRatio"), layers.thicknessRatio},
	                   {QStringLiteral("maxFirstLayerThickness"), layers.maxFirstLayerThickness},
	                   {QStringLiteral("allowDiscontinuity"), layers.allowDiscontinuity}};
}

CfMeshPatchLayers patchLayersFrom(const QJsonObject &obj) {
	CfMeshPatchLayers layers;
	layers.patch = obj[QStringLiteral("patch")].toString();
	layers.nLayers = obj[QStringLiteral("nLayers")].toInt(layers.nLayers);
	layers.thicknessRatio = obj[QStringLiteral("thicknessRatio")].toDouble();
	layers.maxFirstLayerThickness = obj[QStringLiteral("maxFirstLayerThickness")].toDouble();
	layers.allowDiscontinuity = obj[QStringLiteral("allowDiscontinuity")].toBool();
	return layers;
}

template <typename T, typename Convert> QJsonArray arrayOf(const QVector<T> &items, Convert convert) {
	QJsonArray array;
	for (const T &item : items)
		array.append(convert(item));
	return array;
}

template <typename T, typename Convert> QVector<T> vectorOf(const QJsonValue &value, Convert convert) {
	QVector<T> items;
	for (const QJsonValue &item : value.toArray()) {
		if (item.isObject())
			items.append(convert(item.toObject()));
	}
	return items;
}

QJsonArray stringsOf(const QStringList &strings) { return QJsonArray::fromStringList(strings); }

QStringList stringsFrom(const QJsonValue &value) {
	QStringList strings;
	for (const QJsonValue &item : value.toArray()) {
		if (item.isString())
			strings.append(item.toString());
	}
	return strings;
}

// A name cfMesh and OpenFOAM accept as a word
bool isWord(const QString &name) {
	static const QRegularExpression word(QStringLiteral("^[A-Za-z_][A-Za-z0-9_.-]*$"));
	return word.match(name).hasMatch();
}

// The size of a refinement zone: a cell size, or levels above the largest cell, one of them
QString sizeProblem(const QString &zone, double cellSize, int levels) {
	if (cellSize < 0 || levels < 0)
		return zone + QStringLiteral(": sizes cannot be negative.");
	if ((cellSize > 0) == (levels > 0))
		return zone + QStringLiteral(": give either a cell size or additional levels, one of them.");
	return {};
}

QString layersProblem(const CfMeshLayers &layers) {
	if (layers.nLayers < -1)
		return QStringLiteral("Boundary layers: the number of layers cannot be negative.");
	if (layers.thicknessRatio != 0 && !(layers.thicknessRatio > 1))
		return QStringLiteral("Boundary layers: the thickness ratio must be larger than 1.");
	if (layers.maxFirstLayerThickness < 0)
		return QStringLiteral("Boundary layers: the first layer's thickness cannot be negative.");
	if (layers.featureSizeFactor < 0 || layers.featureSizeFactor > 1)
		return QStringLiteral("Boundary layers: the feature size factor must be between zero and one.");
	if (layers.nSmoothNormals < 0 || layers.maxNumIterations < 0 || layers.relThicknessTol < 0)
		return QStringLiteral("Boundary layers: the optimisation parameters cannot be negative.");
	for (const CfMeshPatchLayers &patch : layers.patches) {
		if (!isWord(patch.patch))
			return QStringLiteral("Boundary layers: %1 is not a valid patch name.").arg(patch.patch);
		if (patch.nLayers < -1)
			return QStringLiteral("Boundary layers of %1: the number of layers cannot be negative.").arg(patch.patch);
		if (patch.thicknessRatio != 0 && !(patch.thicknessRatio > 1))
			return QStringLiteral("Boundary layers of %1: the thickness ratio must be larger than 1.").arg(patch.patch);
		if (patch.maxFirstLayerThickness < 0)
			return QStringLiteral("Boundary layers of %1: the first layer's thickness cannot be negative.").arg(patch.patch);
	}
	return {};
}

} // namespace

QJsonObject CfMeshSettings::toJson() const {
	QJsonObject obj{{QStringLiteral("method"), method},
	                {QStringLiteral("maxCellSize"), maxCellSize},
	                {QStringLiteral("boundaryCellSize"), boundaryCellSize},
	                {QStringLiteral("boundaryCellSizeRefinementThickness"), boundaryCellSizeRefinementThickness},
	                {QStringLiteral("minCellSize"), minCellSize},
	                {QStringLiteral("keepCellsIntersectingBoundary"), keepCellsIntersectingBoundary},
	                {QStringLiteral("checkForGluedMesh"), checkForGluedMesh},
	                {QStringLiteral("enforceGeometryConstraints"), enforceGeometryConstraints},
	                {QStringLiteral("decomposePolyhedra"), decomposePolyhedra},
	                {QStringLiteral("localRefinement"), arrayOf(localRefinement, refinementJson)},
	                {QStringLiteral("patchCellSize"), arrayOf(patchCellSize, refinementJson)},
	                {QStringLiteral("subsetCellSize"), arrayOf(subsetCellSize, refinementJson)},
	                {QStringLiteral("objectRefinements"), arrayOf(objectRefinements, objectJson)},
	                {QStringLiteral("surfaceRefinements"), arrayOf(surfaceRefinements, refinementJson)},
	                {QStringLiteral("edgeRefinements"), arrayOf(edgeRefinements, refinementJson)},
	                {QStringLiteral("anisotropicSources"), arrayOf(anisotropicSources, anisotropicJson)},
	                {QStringLiteral("keepCellsIntersectingPatches"), stringsOf(keepCellsIntersectingPatches)},
	                {QStringLiteral("removeCellsIntersectingPatches"), stringsOf(removeCellsIntersectingPatches)},
	                {QStringLiteral("stopAfter"), stopAfter},
	                {QStringLiteral("restartFromLatestStep"), restartFromLatestStep},
	                {QStringLiteral("featureAngle"), featureAngle}};

	QJsonObject layersObj{{QStringLiteral("enabled"), layers.enabled},
	                      {QStringLiteral("nLayers"), layers.nLayers},
	                      {QStringLiteral("thicknessRatio"), layers.thicknessRatio},
	                      {QStringLiteral("maxFirstLayerThickness"), layers.maxFirstLayerThickness},
	                      {QStringLiteral("patchesOnly"), layers.patchesOnly},
	                      {QStringLiteral("patches"), arrayOf(layers.patches, patchLayersJson)},
	                      {QStringLiteral("optimise"), layers.optimise},
	                      {QStringLiteral("untangle"), layers.untangle},
	                      {QStringLiteral("reCalculateNormals"), layers.reCalculateNormals},
	                      {QStringLiteral("nSmoothNormals"), layers.nSmoothNormals},
	                      {QStringLiteral("maxNumIterations"), layers.maxNumIterations},
	                      {QStringLiteral("featureSizeFactor"), layers.featureSizeFactor},
	                      {QStringLiteral("relThicknessTol"), layers.relThicknessTol}};
	obj[QStringLiteral("boundaryLayers")] = layersObj;

	QJsonObject renameObj{{QStringLiteral("defaultName"), renaming.defaultName},
	                      {QStringLiteral("defaultType"), renaming.defaultType}};
	renameObj[QStringLiteral("patches")] = arrayOf(renaming.patches, [](const CfMeshRename &rename) {
		return QJsonObject{{QStringLiteral("patch"), rename.patch},
		                   {QStringLiteral("newName"), rename.newName},
		                   {QStringLiteral("type"), rename.type}};
	});
	obj[QStringLiteral("renameBoundary")] = renameObj;

	QJsonObject quality;
	for (auto it = qualityLimits.cbegin(); it != qualityLimits.cend(); ++it)
		quality.insert(it.key(), it.value());
	obj[QStringLiteral("qualityLimits")] = quality;

	obj[QStringLiteral("improve")] = QJsonObject{{QStringLiteral("nLoops"), improveLoops},
	                                             {QStringLiteral("nIterations"), improveIterations},
	                                             {QStringLiteral("nSurfaceIterations"), improveSurfaceIterations},
	                                             {QStringLiteral("qualityThreshold"), improveQualityThreshold},
	                                             {QStringLiteral("constrainedCellsSet"), constrainedCellsSet}};
	return obj;
}

CfMeshSettings CfMeshSettings::fromJson(const QJsonObject &obj) {
	CfMeshSettings settings;
	settings.method = obj[QStringLiteral("method")].toString(settings.method);
	settings.maxCellSize = obj[QStringLiteral("maxCellSize")].toDouble(settings.maxCellSize);
	settings.boundaryCellSize = obj[QStringLiteral("boundaryCellSize")].toDouble(settings.boundaryCellSize);
	settings.boundaryCellSizeRefinementThickness = obj[QStringLiteral("boundaryCellSizeRefinementThickness")].toDouble();
	settings.minCellSize = obj[QStringLiteral("minCellSize")].toDouble();
	settings.keepCellsIntersectingBoundary = obj[QStringLiteral("keepCellsIntersectingBoundary")].toBool();
	settings.checkForGluedMesh = obj[QStringLiteral("checkForGluedMesh")].toBool();
	settings.enforceGeometryConstraints = obj[QStringLiteral("enforceGeometryConstraints")].toBool();
	settings.decomposePolyhedra = obj[QStringLiteral("decomposePolyhedra")].toBool();
	settings.localRefinement = vectorOf<CfMeshRefinement>(obj[QStringLiteral("localRefinement")], refinementFrom);
	settings.patchCellSize = vectorOf<CfMeshRefinement>(obj[QStringLiteral("patchCellSize")], refinementFrom);
	settings.subsetCellSize = vectorOf<CfMeshRefinement>(obj[QStringLiteral("subsetCellSize")], refinementFrom);
	settings.objectRefinements = vectorOf<CfMeshObject>(obj[QStringLiteral("objectRefinements")], objectFrom);
	settings.surfaceRefinements = vectorOf<CfMeshRefinement>(obj[QStringLiteral("surfaceRefinements")], refinementFrom);
	settings.edgeRefinements = vectorOf<CfMeshRefinement>(obj[QStringLiteral("edgeRefinements")], refinementFrom);
	settings.anisotropicSources = vectorOf<CfMeshAnisotropic>(obj[QStringLiteral("anisotropicSources")], anisotropicFrom);
	settings.keepCellsIntersectingPatches = stringsFrom(obj[QStringLiteral("keepCellsIntersectingPatches")]);
	settings.removeCellsIntersectingPatches = stringsFrom(obj[QStringLiteral("removeCellsIntersectingPatches")]);
	settings.stopAfter = obj[QStringLiteral("stopAfter")].toString();
	settings.restartFromLatestStep = obj[QStringLiteral("restartFromLatestStep")].toBool();
	settings.featureAngle = obj[QStringLiteral("featureAngle")].toDouble(settings.featureAngle);

	const QJsonObject layersObj = obj[QStringLiteral("boundaryLayers")].toObject();
	CfMeshLayers &layers = settings.layers;
	// Projects saved by earlier builds stored -1 for the count and 0 for the ratio when
	// they were unset; the global values are never unset, so those become the defaults
	const CfMeshLayers defaults;
	layers.nLayers = layersObj[QStringLiteral("nLayers")].toInt(defaults.nLayers);
	if (layers.nLayers < 0)
		layers.nLayers = defaults.nLayers;
	layers.thicknessRatio = layersObj[QStringLiteral("thicknessRatio")].toDouble(defaults.thicknessRatio);
	if (!(layers.thicknessRatio > 1))
		layers.thicknessRatio = defaults.thicknessRatio;
	layers.maxFirstLayerThickness = layersObj[QStringLiteral("maxFirstLayerThickness")].toDouble(layers.maxFirstLayerThickness);
	layers.enabled = layersObj[QStringLiteral("enabled")].toBool();
	layers.patchesOnly = layersObj[QStringLiteral("patchesOnly")].toBool();
	layers.patches = vectorOf<CfMeshPatchLayers>(layersObj[QStringLiteral("patches")], patchLayersFrom);
	layers.optimise = layersObj[QStringLiteral("optimise")].toBool();
	layers.untangle = layersObj[QStringLiteral("untangle")].toBool(layers.untangle);
	layers.reCalculateNormals = layersObj[QStringLiteral("reCalculateNormals")].toBool(layers.reCalculateNormals);
	layers.nSmoothNormals = layersObj[QStringLiteral("nSmoothNormals")].toInt();
	layers.maxNumIterations = layersObj[QStringLiteral("maxNumIterations")].toInt();
	layers.featureSizeFactor = layersObj[QStringLiteral("featureSizeFactor")].toDouble();
	layers.relThicknessTol = layersObj[QStringLiteral("relThicknessTol")].toDouble();

	const QJsonObject renameObj = obj[QStringLiteral("renameBoundary")].toObject();
	settings.renaming.defaultName = renameObj[QStringLiteral("defaultName")].toString();
	settings.renaming.defaultType = renameObj[QStringLiteral("defaultType")].toString();
	settings.renaming.patches = vectorOf<CfMeshRename>(renameObj[QStringLiteral("patches")], [](const QJsonObject &item) {
		return CfMeshRename{item[QStringLiteral("patch")].toString(), item[QStringLiteral("newName")].toString(),
		                    item[QStringLiteral("type")].toString()};
	});

	const QJsonObject quality = obj[QStringLiteral("qualityLimits")].toObject();
	for (auto it = quality.constBegin(); it != quality.constEnd(); ++it)
		settings.qualityLimits.insert(it.key(), it.value().toDouble());

	const QJsonObject improve = obj[QStringLiteral("improve")].toObject();
	settings.improveLoops = improve[QStringLiteral("nLoops")].toInt(settings.improveLoops);
	settings.improveIterations = improve[QStringLiteral("nIterations")].toInt(settings.improveIterations);
	settings.improveSurfaceIterations = improve[QStringLiteral("nSurfaceIterations")].toInt(settings.improveSurfaceIterations);
	settings.improveQualityThreshold = improve[QStringLiteral("qualityThreshold")].toDouble(settings.improveQualityThreshold);
	settings.constrainedCellsSet = improve[QStringLiteral("constrainedCellsSet")].toString();
	return settings;
}

QStringList CfMeshSettings::methods() {
	return {QStringLiteral("cartesianMesh"), QStringLiteral("tetMesh"), QStringLiteral("pMesh")};
}

QStringList CfMeshSettings::stopPoints() {
	return {QStringLiteral("templateGeneration"),       QStringLiteral("surfaceTopology"),
	        QStringLiteral("surfaceProjection"),        QStringLiteral("patchAssignment"),
	        QStringLiteral("edgeExtraction"),           QStringLiteral("boundaryLayerGeneration"),
	        QStringLiteral("meshOptimisation"),         QStringLiteral("boundaryLayerRefinement")};
}

QStringList CfMeshSettings::objectTypes() {
	return {QStringLiteral("box"), QStringLiteral("sphere"), QStringLiteral("cone"), QStringLiteral("hollowCone"),
	        QStringLiteral("line")};
}

QStringList CfMeshSettings::anisotropicTypes() { return {QStringLiteral("box"), QStringLiteral("plane")}; }

QStringList CfMeshSettings::renameTypes() {
	return {QStringLiteral("patch"), QStringLiteral("wall"), QStringLiteral("symmetryPlane"), QStringLiteral("empty")};
}

QStringList CfMeshSettings::qualityKeywords() {
	return {QStringLiteral("maxNonOrthogonality"), QStringLiteral("maxSkewness"),
	        QStringLiteral("minPyramidVolume"),    QStringLiteral("faceFlatness"),
	        QStringLiteral("minCellPartTetrahedra"), QStringLiteral("minimumFaceArea")};
}

QString CfMeshSettings::validationError() const {
	if (!methods().contains(method))
		return QStringLiteral("Unknown cfMesh method: %1.").arg(method);
	if (maxCellSize < 0 || boundaryCellSize < 0 || boundaryCellSizeRefinementThickness < 0 || minCellSize < 0)
		return QStringLiteral("Cell sizes cannot be negative.");
	if (!(featureAngle > 0 && featureAngle < 180))
		return QStringLiteral("The feature angle must be between 0 and 180 degrees.");

	for (const CfMeshRefinement &zone : localRefinement) {
		if (!isWord(zone.name))
			return QStringLiteral("Local refinement: %1 is not a valid patch or subset name.").arg(zone.name);
		if (const QString problem = sizeProblem(QStringLiteral("Local refinement %1").arg(zone.name), zone.cellSize, zone.additionalLevels); !problem.isEmpty())
			return problem;
		if (zone.refinementThickness < 0)
			return QStringLiteral("Local refinement %1: the thickness cannot be negative.").arg(zone.name);
	}
	for (const QVector<CfMeshRefinement> *sizes : {&patchCellSize, &subsetCellSize}) {
		for (const CfMeshRefinement &size : *sizes) {
			if (!isWord(size.name) || !(size.cellSize > 0))
				return QStringLiteral("Cell size of %1: a valid name, and a cell size above zero.").arg(size.name);
		}
	}
	for (const CfMeshObject &object : objectRefinements) {
		if (!isWord(object.name))
			return QStringLiteral("Object refinement: %1 is not a valid name.").arg(object.name);
		const QString zone = QStringLiteral("Object refinement %1").arg(object.name);
		if (!objectTypes().contains(object.type))
			return zone + QStringLiteral(": unknown type %1.").arg(object.type);
		if (const QString problem = sizeProblem(zone, object.cellSize, object.additionalLevels); !problem.isEmpty())
			return problem;
		if (object.refinementThickness < 0)
			return zone + QStringLiteral(": the thickness cannot be negative.");
		const bool sameEnds = object.p0 == object.p1;
		if (object.type == QLatin1String("box") && (object.lengths[0] <= 0 || object.lengths[1] <= 0 || object.lengths[2] <= 0))
			return zone + QStringLiteral(": the box lengths must be above zero.");
		if (object.type == QLatin1String("sphere") && !(object.radius > 0))
			return zone + QStringLiteral(": the radius must be above zero.");
		if ((object.type == QLatin1String("cone") || object.type == QLatin1String("line")) && sameEnds)
			return zone + QStringLiteral(": the two points must differ.");
		if (object.type == QLatin1String("cone") && (object.radius0 < 0 || object.radius1 < 0 || object.radius0 + object.radius1 <= 0))
			return zone + QStringLiteral(": the radii cannot be negative, and one must be above zero.");
		if (object.type == QLatin1String("hollowCone")) {
			if (sameEnds)
				return zone + QStringLiteral(": the two points must differ.");
			if (object.radius0Inner < 0 || object.radius1Inner < 0 || object.radius0Inner >= object.radius0Outer ||
			    object.radius1Inner >= object.radius1Outer)
				return zone + QStringLiteral(": each inner radius must be below its outer one.");
		}
	}
	for (const CfMeshRefinement &zone : surfaceRefinements) {
		if (zone.file.isEmpty() || zone.name.isEmpty())
			return QStringLiteral("Surface refinement needs a name and a surface file.");
		if (const QString problem = sizeProblem(QStringLiteral("Surface refinement %1").arg(zone.name), zone.cellSize, zone.additionalLevels); !problem.isEmpty())
			return problem;
	}
	for (const CfMeshRefinement &zone : edgeRefinements) {
		if (zone.file.isEmpty() || zone.name.isEmpty())
			return QStringLiteral("Edge refinement needs a name and an edge file.");
		if (const QString problem = sizeProblem(QStringLiteral("Edge refinement %1").arg(zone.name), zone.cellSize, zone.additionalLevels); !problem.isEmpty())
			return problem;
	}
	if (const QString problem = layersProblem(layers); !problem.isEmpty())
		return problem;
	for (const CfMeshAnisotropic &source : anisotropicSources) {
		if (!isWord(source.name) || !anisotropicTypes().contains(source.type))
			return QStringLiteral("Anisotropic source %1: a box or a plane, with a valid name.").arg(source.name);
		if (source.type == QLatin1String("box") &&
		    (source.lengths[0] <= 0 || source.lengths[1] <= 0 || source.lengths[2] <= 0 || source.scales[0] <= 0 ||
		     source.scales[1] <= 0 || source.scales[2] <= 0))
			return QStringLiteral("Anisotropic box %1: lengths and scales must be above zero.").arg(source.name);
		if (source.type == QLatin1String("plane") &&
		    (source.normal[0] == 0 && source.normal[1] == 0 && source.normal[2] == 0))
			return QStringLiteral("Anisotropic plane %1 needs a normal.").arg(source.name);
		if (source.type == QLatin1String("plane") && (source.scalingFactor <= 0 || source.scalingDistance <= 0))
			return QStringLiteral("Anisotropic plane %1: the scaling distance and factor must be above zero.").arg(source.name);
	}
	for (const QString &patch : keepCellsIntersectingPatches) {
		if (!isWord(patch))
			return QStringLiteral("Keep cells: %1 is not a valid patch name.").arg(patch);
	}
	for (const QString &patch : removeCellsIntersectingPatches) {
		if (!isWord(patch))
			return QStringLiteral("Remove cells: %1 is not a valid patch name.").arg(patch);
	}
	if (!renaming.defaultName.isEmpty() && !isWord(renaming.defaultName))
		return QStringLiteral("Renaming: %1 is not a valid patch name.").arg(renaming.defaultName);
	for (const CfMeshRename &rename : renaming.patches) {
		if (!isWord(rename.patch) || (!rename.newName.isEmpty() && !isWord(rename.newName)))
			return QStringLiteral("Renaming: %1 is not a valid patch name.").arg(rename.newName.isEmpty() ? rename.patch : rename.newName);
	}
	if (!stopAfter.isEmpty() && !stopPoints().contains(stopAfter))
		return QStringLiteral("Unknown workflow step to stop after: %1.").arg(stopAfter);
	for (auto it = qualityLimits.cbegin(); it != qualityLimits.cend(); ++it) {
		if (!qualityKeywords().contains(it.key()) || it.value() < 0)
			return QStringLiteral("Mesh quality: %1 is not a limit cfMesh reads.").arg(it.key());
	}
	if (improveLoops < 0 || improveIterations < 0 || improveSurfaceIterations < 0 || improveQualityThreshold < 0)
		return QStringLiteral("Mesh quality: the improvement counts and threshold cannot be negative.");
	if (!constrainedCellsSet.isEmpty() && !isWord(constrainedCellsSet))
		return QStringLiteral("Mesh quality: %1 is not a valid cell set name.").arg(constrainedCellsSet);
	return {};
}

QJsonObject SnappySettings::toJson() const {
	QJsonObject obj{{QStringLiteral("surfaceLevelMin"), surfaceLevelMin},
	                {QStringLiteral("surfaceLevelMax"), surfaceLevelMax},
	                {QStringLiteral("extractFeatures"), extractFeatures},
	                {QStringLiteral("featureAngle"), featureAngle},
	                {QStringLiteral("featureLevel"), featureLevel},
	                {QStringLiteral("featureOpenEdges"), featureOpenEdges},
	                {QStringLiteral("featureNonManifoldEdges"), featureNonManifoldEdges},
	                {QStringLiteral("featureMinLength"), featureMinLength},
	                {QStringLiteral("featureMinEdges"), featureMinEdges},
	                {QStringLiteral("cellsBetweenLevels"), cellsBetweenLevels},
	                {QStringLiteral("regionEnabled"), hasRegion},
	                {QStringLiteral("regionMin"), toArray(regionMin)},
	                {QStringLiteral("regionMax"), toArray(regionMax)},
	                {QStringLiteral("regionLevel"), regionLevel},
	                {QStringLiteral("addLayers"), addLayers},
	                {QStringLiteral("layers"), layers},
	                {QStringLiteral("expansionRatio"), expansionRatio},
	                {QStringLiteral("finalLayerThickness"), finalLayerThickness},
	                {QStringLiteral("minThickness"), minThickness},
	                {QStringLiteral("processors"), processors},
	                {QStringLiteral("reconstruct"), reconstruct},
	                {QStringLiteral("separateSteps"), separateSteps}};
	if (hasLocation)
		obj[QStringLiteral("location")] = toArray(location);
	QJsonObject perPatch;
	for (auto it = patchMesh.cbegin(); it != patchMesh.cend(); ++it)
		perPatch[it.key()] = QJsonObject{{QStringLiteral("refine"), it.value().refine},
		                                 {QStringLiteral("levelMin"), it.value().levelMin},
		                                 {QStringLiteral("levelMax"), it.value().levelMax},
		                                 {QStringLiteral("layers"), it.value().layers}};
	if (!perPatch.isEmpty())
		obj[QStringLiteral("patchMesh")] = perPatch;
	if (multiRegion()) {
		QJsonArray list;
		for (const MeshRegion &region : regions) {
			QJsonObject entry{{QStringLiteral("name"), region.name}, {QStringLiteral("type"), region.type}};
			if (region.hasLocation)
				entry[QStringLiteral("location")] = toArray(region.location);
			if (!region.geometry.isEmpty())
				entry[QStringLiteral("geometry")] = region.geometry;
			list.append(entry);
		}
		obj[QStringLiteral("regions")] = list;
		obj[QStringLiteral("defaultRegion")] = QJsonObject{{QStringLiteral("name"), defaultRegion},
		                                                   {QStringLiteral("type"), defaultRegionType},
		                                                   {QStringLiteral("kept"), defaultRegionKept}};
	}
	QJsonArray merges;
	for (const PatchMerge &merge : patchMerges)
		merges.append(QJsonObject{{QStringLiteral("region"), merge.region},
		                          {QStringLiteral("into"), merge.into},
		                          {QStringLiteral("patches"), QJsonArray::fromStringList(merge.patches)}});
	if (!merges.isEmpty())
		obj[QStringLiteral("patchMerges")] = merges;
	if (mergeSmallWalls)
		obj[QStringLiteral("mergeSmallWalls")] = QJsonObject{{QStringLiteral("faces"), smallWallFaces}};
	return obj;
}

SnappySettings SnappySettings::fromJson(const QJsonObject &obj) {
	SnappySettings settings;
	const auto readInt = [&obj](const char *key, int &value) {
		value = obj[QLatin1String(key)].toInt(value);
	};
	const auto readDouble = [&obj](const char *key, double &value) {
		value = obj[QLatin1String(key)].toDouble(value);
	};
	readInt("surfaceLevelMin", settings.surfaceLevelMin);
	readInt("surfaceLevelMax", settings.surfaceLevelMax);
	readInt("featureLevel", settings.featureLevel);
	readInt("featureMinEdges", settings.featureMinEdges);
	readDouble("featureAngle", settings.featureAngle);
	readDouble("featureMinLength", settings.featureMinLength);
	// Projects from before this option always ran it
	settings.extractFeatures = obj[QStringLiteral("extractFeatures")].toBool(settings.extractFeatures);
	settings.featureOpenEdges = obj[QStringLiteral("featureOpenEdges")].toBool(settings.featureOpenEdges);
	settings.featureNonManifoldEdges = obj[QStringLiteral("featureNonManifoldEdges")].toBool(settings.featureNonManifoldEdges);
	readInt("cellsBetweenLevels", settings.cellsBetweenLevels);
	readInt("regionLevel", settings.regionLevel);
	readInt("layers", settings.layers);
	readInt("processors", settings.processors);
	readDouble("expansionRatio", settings.expansionRatio);
	readDouble("finalLayerThickness", settings.finalLayerThickness);
	readDouble("minThickness", settings.minThickness);
	settings.hasRegion = obj[QStringLiteral("regionEnabled")].toBool();
	settings.addLayers = obj[QStringLiteral("addLayers")].toBool();
	settings.reconstruct = obj[QStringLiteral("reconstruct")].toBool(settings.reconstruct);
	settings.separateSteps = obj[QStringLiteral("separateSteps")].toBool();
	readArray(obj[QStringLiteral("regionMin")], settings.regionMin);
	readArray(obj[QStringLiteral("regionMax")], settings.regionMax);
	if (obj.contains(QStringLiteral("location"))) {
		settings.hasLocation = true;
		readArray(obj[QStringLiteral("location")], settings.location);
	}
	const QJsonObject perPatch = obj[QStringLiteral("patchMesh")].toObject();
	for (auto it = perPatch.constBegin(); it != perPatch.constEnd(); ++it) {
		const QJsonObject entry = it.value().toObject();
		PatchMeshSettings patch;
		patch.refine = entry[QStringLiteral("refine")].toBool();
		patch.levelMin = qBound(0, entry[QStringLiteral("levelMin")].toInt(patch.levelMin), 10);
		patch.levelMax = qBound(patch.levelMin, entry[QStringLiteral("levelMax")].toInt(patch.levelMax), 10);
		patch.layers = entry[QStringLiteral("layers")].toInt(patch.layers);
		settings.patchMesh[it.key()] = patch;
	}
	for (const QJsonValue &value : obj[QStringLiteral("regions")].toArray()) {
		const QJsonObject entry = value.toObject();
		MeshRegion region;
		region.name = entry[QStringLiteral("name")].toString();
		region.type = entry[QStringLiteral("type")].toString(region.type);
		region.geometry = entry[QStringLiteral("geometry")].toString();
		if (entry.contains(QStringLiteral("location"))) {
			region.hasLocation = true;
			readArray(entry[QStringLiteral("location")], region.location);
		}
		settings.regions << region;
	}
	const QJsonObject first = obj[QStringLiteral("defaultRegion")].toObject();
	settings.defaultRegion = first[QStringLiteral("name")].toString(settings.defaultRegion);
	settings.defaultRegionType = first[QStringLiteral("type")].toString(settings.defaultRegionType);
	settings.defaultRegionKept = first[QStringLiteral("kept")].toBool(settings.defaultRegionKept);
	for (const QJsonValue &value : obj[QStringLiteral("patchMerges")].toArray()) {
		const QJsonObject entry = value.toObject();
		PatchMerge merge;
		merge.region = entry[QStringLiteral("region")].toString();
		merge.into = entry[QStringLiteral("into")].toString(merge.into);
		for (const QJsonValue &patch : entry[QStringLiteral("patches")].toArray())
			merge.patches << patch.toString();
		if (!merge.region.isEmpty() && !merge.into.isEmpty() && !merge.patches.isEmpty())
			settings.patchMerges << merge;
	}
	if (obj.contains(QStringLiteral("mergeSmallWalls"))) {
		settings.mergeSmallWalls = true;
		settings.smallWallFaces = qMax(1, obj[QStringLiteral("mergeSmallWalls")].toObject()[QStringLiteral("faces")].toInt(100));
	}
	return settings;
}

QStringList StlPatch::types() {
	return {QStringLiteral("wall"), QStringLiteral("inlet"), QStringLiteral("outlet"), QStringLiteral("symmetry"), QStringLiteral("patch")};
}

QString StlPatch::typeFromName(const QString &name) {
	const QString lower = name.toLower();
	// Wall first, as an inletWall is the wall of an inlet
	for (const char *type : {"wall", "inlet", "outlet", "symmetry"}) {
		if (lower.contains(QLatin1String(type)))
			return QLatin1String(type);
	}
	return QStringLiteral("patch");
}

QString StlPatch::foamType() const {
	return type == QLatin1String("wall") || type == QLatin1String("symmetry") ? type : QStringLiteral("patch");
}

QString meshingMethodId(MeshingMethod method) {
	switch (method) {
	case MeshingMethod::SnappyHexMesh: return QStringLiteral("snappyHexMesh");
	case MeshingMethod::CfMesh: return QStringLiteral("cfMesh");
	case MeshingMethod::None: break;
	}
	return {};
}

MeshingMethod meshingMethodFromId(const QString &id) {
	for (MeshingMethod method : {MeshingMethod::SnappyHexMesh, MeshingMethod::CfMesh}) {
		if (meshingMethodId(method) == id)
			return method;
	}
	return MeshingMethod::None;
}

void CaseModel::writeTo(QJsonObject &obj) const {
	obj[QStringLiteral("solver")] = solver;
	if (caseDirectory.isEmpty())
		obj.remove(QStringLiteral("caseDirectory"));
	else
		obj[QStringLiteral("caseDirectory")] = caseDirectory;
	if (blockMesh.hasDomain)
		obj[QStringLiteral("blockMesh")] = blockMesh.toJson();
	obj[QStringLiteral("snappyHexMesh")] = snappy.toJson();
	obj[QStringLiteral("cfMesh")] = cfMesh.toJson();
	if (!meshMethod.isEmpty())
		obj[QStringLiteral("meshMethod")] = meshMethod;
	else
		obj.remove(QStringLiteral("meshMethod"));
	obj[QStringLiteral("meshingMethod")] = meshingMethodId(meshingMethod);
	if (renumberMesh)
		obj[QStringLiteral("renumberMesh")] = true;
	else
		obj.remove(QStringLiteral("renumberMesh"));
	if (importedMesh.exists())
		obj[QStringLiteral("importedMesh")] = QJsonObject{{QStringLiteral("file"), importedMesh.file},
		                                                  {QStringLiteral("scale"), importedMesh.scale},
		                                                  {QStringLiteral("format"), importedMesh.format}};
	else
		obj.remove(QStringLiteral("importedMesh"));
	QJsonObject generated;
	for (auto it = generatedFiles.cbegin(); it != generatedFiles.cend(); ++it)
		generated[it.key()] = it.value();
	if (!generated.isEmpty())
		obj[QStringLiteral("generatedFiles")] = generated;
	if (geometry.isEmpty())
		obj.remove(QStringLiteral("geometry"));
	else
		obj[QStringLiteral("geometry")] = QJsonArray::fromStringList(geometry);
	if (suppressed.isEmpty())
		obj.remove(QStringLiteral("suppressed"));
	else
		obj[QStringLiteral("suppressed")] = QJsonArray::fromStringList(suppressed);
	QJsonObject patchesByStl;
	for (auto it = stlPatches.cbegin(); it != stlPatches.cend(); ++it) {
		QJsonArray patches;
		for (const StlPatch &patch : it.value()) {
			QJsonObject entry{{QStringLiteral("name"), patch.name},
			                  {QStringLiteral("type"), patch.type},
			                  {QStringLiteral("parts"), QJsonArray::fromStringList(patch.parts)}};
			if (patch.rest)
				entry[QStringLiteral("rest")] = true;
			patches.append(entry);
		}
		patchesByStl[it.key()] = patches;
	}
	if (patchesByStl.isEmpty())
		obj.remove(QStringLiteral("stlPatches"));
	else
		obj[QStringLiteral("stlPatches")] = patchesByStl;
	QJsonArray cadItems;
	for (const CadItem &item : cad)
		cadItems.append(item.toJson());
	if (cadItems.isEmpty())
		obj.remove(QStringLiteral("cad"));
	else
		obj[QStringLiteral("cad")] = cadItems;
	obj[QStringLiteral("physics")] = setup.toJson();
}

QJsonObject CadItem::toJson() const {
	QJsonObject obj{{QStringLiteral("id"), id}, {QStringLiteral("file"), file}, {QStringLiteral("kind"), kind}};
	if (!source.isEmpty())
		obj[QStringLiteral("source")] = source;
	if (!ports.isEmpty())
		obj[QStringLiteral("ports")] = QJsonArray::fromStringList(ports);
	if (!meshed)
		obj[QStringLiteral("meshed")] = false;
	if (hasLocation)
		obj[QStringLiteral("location")] = QJsonArray{location[0], location[1], location[2]};
	if (!stl.isEmpty()) {
		obj[QStringLiteral("stl")] = stl;
		obj[QStringLiteral("convertedHash")] = convertedHash;
	}
	if (!job.isEmpty())
		obj[QStringLiteral("job")] = job;
	if (!madeIn.isEmpty())
		obj[QStringLiteral("madeIn")] = madeIn;
	if (!CadOrientation::isIdentity(turn)) {
		QJsonArray values;
		for (const double value : turn)
			values.append(value);
		obj[QStringLiteral("turn")] = values;
	}
	return obj;
}

CadItem CadItem::fromJson(const QJsonObject &obj) {
	CadItem item;
	item.id = obj[QStringLiteral("id")].toString();
	item.file = obj[QStringLiteral("file")].toString();
	item.kind = obj[QStringLiteral("kind")].toString(QStringLiteral("part"));
	item.source = obj[QStringLiteral("source")].toString();
	for (const QJsonValue &port : obj[QStringLiteral("ports")].toArray())
		item.ports.append(port.toString());
	item.meshed = obj[QStringLiteral("meshed")].toBool(true);
	const QJsonArray location = obj[QStringLiteral("location")].toArray();
	item.hasLocation = location.size() == 3;
	for (int axis = 0; item.hasLocation && axis < 3; ++axis)
		item.location[size_t(axis)] = location[axis].toDouble();
	item.stl = obj[QStringLiteral("stl")].toString();
	item.convertedHash = obj[QStringLiteral("convertedHash")].toString();
	item.job = obj[QStringLiteral("job")].toObject();
	item.madeIn = obj[QStringLiteral("madeIn")].toString();
	const QJsonArray turn = obj[QStringLiteral("turn")].toArray();
	if (turn.size() == 9) {
		for (int i = 0; i < 9; ++i)
			item.turn[size_t(i)] = turn[i].toDouble();
	}
	return item;
}

CaseModel CaseModel::fromJson(const QJsonObject &obj) {
	CaseModel model;
	model.solver = obj[QStringLiteral("solver")].toString();
	model.caseDirectory = obj[QStringLiteral("caseDirectory")].toString();
	if (obj.contains(QStringLiteral("blockMesh")))
		model.blockMesh = BlockMeshSettings::fromJson(obj[QStringLiteral("blockMesh")].toObject());
	model.snappy = SnappySettings::fromJson(obj[QStringLiteral("snappyHexMesh")].toObject());
	model.cfMesh = CfMeshSettings::fromJson(obj[QStringLiteral("cfMesh")].toObject());
	model.meshMethod = obj[QStringLiteral("meshMethod")].toString();
	model.meshingMethod = meshingMethodFromId(obj[QStringLiteral("meshingMethod")].toString());
	model.renumberMesh = obj[QStringLiteral("renumberMesh")].toBool(false);
	if (model.meshingMethod == MeshingMethod::None)
		model.meshingMethod = model.meshMethod == meshingMethodId(MeshingMethod::CfMesh) ? MeshingMethod::CfMesh
		                                                                                : MeshingMethod::SnappyHexMesh;
	const QJsonObject imported = obj[QStringLiteral("importedMesh")].toObject();
	model.importedMesh.file = imported[QStringLiteral("file")].toString();
	model.importedMesh.scale = imported[QStringLiteral("scale")].toDouble(1);
	model.importedMesh.format = imported[QStringLiteral("format")].toString(QStringLiteral("fluent"));
	const QJsonObject generated = obj[QStringLiteral("generatedFiles")].toObject();
	for (auto it = generated.constBegin(); it != generated.constEnd(); ++it)
		model.generatedFiles[it.key()] = it.value().toString();
	for (const QJsonValue &file : obj[QStringLiteral("geometry")].toArray())
		model.geometry.append(file.toString());
	for (const QJsonValue &id : obj[QStringLiteral("suppressed")].toArray())
		model.suppressed.append(id.toString());
	const QJsonObject patchesByStl = obj[QStringLiteral("stlPatches")].toObject();
	for (auto it = patchesByStl.constBegin(); it != patchesByStl.constEnd(); ++it) {
		for (const QJsonValue &value : it.value().toArray()) {
			const QJsonObject entry = value.toObject();
			StlPatch patch;
			patch.name = entry[QStringLiteral("name")].toString();
			patch.type = entry[QStringLiteral("type")].toString(StlPatch::typeFromName(patch.name));
			patch.rest = entry[QStringLiteral("rest")].toBool();
			for (const QJsonValue &part : entry[QStringLiteral("parts")].toArray())
				patch.parts.append(part.toString());
			model.stlPatches[it.key()].append(patch);
		}
	}
	for (const QJsonValue &value : obj[QStringLiteral("cad")].toArray()) {
		const CadItem item = CadItem::fromJson(value.toObject());
		if (!item.id.isEmpty() && !item.file.isEmpty())
			model.cad.append(item);
	}
	// Projects from before physics settings have the one fluid region; format 1 migrates
	model.setup = CaseSetup::fromJson(obj[QStringLiteral("physics")].toObject());
	return model;
}

QJsonObject SnappySettings::regionSelector() const {
	return hasRegion ? Selector::box(regionMin, regionMax) : QJsonObject();
}

bool SnappySettings::setRegionSelector(const QJsonObject &selector) {
	std::array<double, 3> min{}, max{};
	if (!Selector::boxCorners(selector, min, max))
		return false;
	hasRegion = true;
	regionMin = min;
	regionMax = max;
	return true;
}

bool createCaseSkeleton(const QString &caseDirectory, QString *error) {
	const QDir root(caseDirectory);
	for (const char *name : {"0", "constant", "system", "logs"}) {
		if (!root.mkpath(QString::fromLatin1(name))) {
			*error = QStringLiteral("Cannot create directory: ") + root.filePath(QString::fromLatin1(name));
			return false;
		}
	}
	QFile marker(root.filePath(QStringLiteral("case.foam")));
	if (!marker.exists() && !marker.open(QIODevice::WriteOnly)) {
		*error = QStringLiteral("Cannot create file: ") + marker.fileName();
		return false;
	}
	return true;
}
