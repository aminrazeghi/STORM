#include "CaseModel.h"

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

int SnappySettings::patchLayers(const QString &patch, bool wall) const {
	const int own = patchMesh.value(patch).layers;
	return own >= 0 ? own : (wall ? layers : 0);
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
	if (addLayers) {
		if (layers < 1)
			return QStringLiteral("There must be at least one layer.");
		if (!(expansionRatio >= 1))
			return QStringLiteral("The layers' expansion ratio must be at least 1.");
		if (!(finalLayerThickness > 0) || !(minThickness > 0) || minThickness > finalLayerThickness)
			return QStringLiteral("Layer thicknesses must be above zero, and the minimum no more than the final layer's.");
	}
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

void CaseModel::writeTo(QJsonObject &obj) const {
	obj[QStringLiteral("solver")] = solver;
	if (caseDirectory.isEmpty())
		obj.remove(QStringLiteral("caseDirectory"));
	else
		obj[QStringLiteral("caseDirectory")] = caseDirectory;
	if (blockMesh.hasDomain)
		obj[QStringLiteral("blockMesh")] = blockMesh.toJson();
	obj[QStringLiteral("snappyHexMesh")] = snappy.toJson();
	if (!meshMethod.isEmpty())
		obj[QStringLiteral("meshMethod")] = meshMethod;
	else
		obj.remove(QStringLiteral("meshMethod"));
	if (importedMesh.exists())
		obj[QStringLiteral("importedMesh")] = QJsonObject{{QStringLiteral("file"), importedMesh.file},
		                                                  {QStringLiteral("scale"), importedMesh.scale}};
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
	QJsonArray regionArray;
	for (const Region &region : regions)
		regionArray.append(region.toJson());
	obj[QStringLiteral("physics")] = QJsonObject{{QStringLiteral("regions"), regionArray},
	                                             {QStringLiteral("controls"), QJsonObject::fromVariantMap(runControls)}};
}

CaseModel CaseModel::fromJson(const QJsonObject &obj) {
	CaseModel model;
	model.solver = obj[QStringLiteral("solver")].toString();
	model.caseDirectory = obj[QStringLiteral("caseDirectory")].toString();
	if (obj.contains(QStringLiteral("blockMesh")))
		model.blockMesh = BlockMeshSettings::fromJson(obj[QStringLiteral("blockMesh")].toObject());
	model.snappy = SnappySettings::fromJson(obj[QStringLiteral("snappyHexMesh")].toObject());
	model.meshMethod = obj[QStringLiteral("meshMethod")].toString();
	const QJsonObject imported = obj[QStringLiteral("importedMesh")].toObject();
	model.importedMesh.file = imported[QStringLiteral("file")].toString();
	model.importedMesh.scale = imported[QStringLiteral("scale")].toDouble(1);
	const QJsonObject generated = obj[QStringLiteral("generatedFiles")].toObject();
	for (auto it = generated.constBegin(); it != generated.constEnd(); ++it)
		model.generatedFiles[it.key()] = it.value().toString();
	for (const QJsonValue &file : obj[QStringLiteral("geometry")].toArray())
		model.geometry.append(file.toString());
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
	// Projects from before physics settings have the one fluid region
	const QJsonObject physics = obj[QStringLiteral("physics")].toObject();
	const QJsonArray regionArray = physics[QStringLiteral("regions")].toArray();
	if (!regionArray.isEmpty()) {
		model.regions.clear();
		for (const QJsonValue &region : regionArray)
			model.regions.append(Region::fromJson(region.toObject()));
	}
	model.runControls = physics[QStringLiteral("controls")].toObject().toVariantMap();
	return model;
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
