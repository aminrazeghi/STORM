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

void CaseModel::writeTo(QJsonObject &obj) const {
	obj[QStringLiteral("solver")] = solver;
	if (caseDirectory.isEmpty())
		obj.remove(QStringLiteral("caseDirectory"));
	else
		obj[QStringLiteral("caseDirectory")] = caseDirectory;
	if (blockMesh.hasDomain)
		obj[QStringLiteral("blockMesh")] = blockMesh.toJson();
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
}

CaseModel CaseModel::fromJson(const QJsonObject &obj) {
	CaseModel model;
	model.solver = obj[QStringLiteral("solver")].toString();
	model.caseDirectory = obj[QStringLiteral("caseDirectory")].toString();
	if (obj.contains(QStringLiteral("blockMesh")))
		model.blockMesh = BlockMeshSettings::fromJson(obj[QStringLiteral("blockMesh")].toObject());
	const QJsonObject imported = obj[QStringLiteral("importedMesh")].toObject();
	model.importedMesh.file = imported[QStringLiteral("file")].toString();
	model.importedMesh.scale = imported[QStringLiteral("scale")].toDouble(1);
	const QJsonObject generated = obj[QStringLiteral("generatedFiles")].toObject();
	for (auto it = generated.constBegin(); it != generated.constEnd(); ++it)
		model.generatedFiles[it.key()] = it.value().toString();
	for (const QJsonValue &file : obj[QStringLiteral("geometry")].toArray())
		model.geometry.append(file.toString());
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
