#include "StlFile.h"

#include <QFile>
#include <QMap>
#include <QSaveFile>

#include <cstring>

const QString kUnnamedStlPart = QStringLiteral("whole");

namespace {

const int kBinaryHeader = 84;
const int kBinaryTriangle = 50;

// An ASCII file may not start with "solid" in a binary one's header, and a binary
// one's header may, so only its exact size tells them apart
bool isBinary(const QByteArray &contents) {
	if (contents.size() < kBinaryHeader)
		return false;
	quint32 triangles = 0;
	std::memcpy(&triangles, contents.constData() + 80, sizeof(triangles));
	return contents.size() == kBinaryHeader + qint64(triangles) * kBinaryTriangle;
}

bool isSolidLine(const QByteArray &line) {
	return line == "solid" || line.startsWith("solid ") || line.startsWith("solid\t");
}

QString solidName(const QByteArray &line) {
	const QString name = QString::fromUtf8(line.mid(5)).trimmed();
	return name.isEmpty() ? kUnnamedStlPart : name;
}

QByteArray binaryFacets(const QByteArray &contents) {
	QByteArray text;
	for (qint64 at = kBinaryHeader; at + kBinaryTriangle <= contents.size(); at += kBinaryTriangle) {
		float values[12];
		std::memcpy(values, contents.constData() + at, sizeof(values));
		const auto triple = [&values](int first) {
			return QByteArray::number(values[first], 'g', 9) + ' ' + QByteArray::number(values[first + 1], 'g', 9) + ' ' +
			       QByteArray::number(values[first + 2], 'g', 9) + '\n';
		};
		text += "  facet normal " + triple(0) + "    outer loop\n";
		for (const int corner : {3, 6, 9})
			text += "      vertex " + triple(corner);
		text += "    endloop\n  endfacet\n";
	}
	return text;
}

} // namespace

QStringList stlBlockNames(const QString &path) {
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly))
		return {};
	if (isBinary(file.readAll()))
		return {kUnnamedStlPart};
	file.seek(0);
	QStringList names;
	while (!file.atEnd()) {
		const QByteArray line = file.readLine().trimmed();
		if (isSolidLine(line))
			names << solidName(line);
	}
	return names;
}

QStringList stlPartNames(const QString &path) {
	QStringList parts;
	for (const QString &name : stlBlockNames(path)) {
		if (!parts.contains(name))
			parts << name;
	}
	return parts;
}

bool writeStlWithPatches(const QString &source, const QString &target, const QVector<StlPatch> &patches, QString *error) {
	QFile input(source);
	if (!input.open(QIODevice::ReadOnly)) {
		*error = QStringLiteral("Cannot read %1.").arg(source);
		return false;
	}
	const QByteArray contents = input.readAll();

	// Each part's facets, copied as they are so no coordinate changes
	QStringList order;
	QMap<QString, QByteArray> facets;
	if (isBinary(contents)) {
		order << kUnnamedStlPart;
		facets[kUnnamedStlPart] = binaryFacets(contents);
	} else {
		QString current;
		bool inside = false;
		for (const QByteArray &line : contents.split('\n')) {
			const QByteArray trimmed = line.trimmed();
			if (isSolidLine(trimmed)) {
				current = solidName(trimmed);
				inside = true;
				if (!order.contains(current))
					order << current;
			} else if (trimmed.startsWith("endsolid")) {
				inside = false;
			} else if (inside) {
				facets[current] += line + '\n';
			}
		}
	}

	QByteArray output;
	const auto writeSolid = [&output](const QString &name, const QByteArray &body) {
		const QByteArray utf8 = name.toUtf8();
		output += "solid " + utf8 + '\n' + body + "endsolid " + utf8 + '\n';
	};
	for (const StlPatch &patch : patches) {
		QByteArray body;
		for (const QString &part : patch.parts) {
			body += facets.value(part);
			order.removeAll(part);
		}
		if (body.isEmpty()) {
			*error = QStringLiteral("Patch %1 has no triangles in %2.").arg(patch.name, source);
			return false;
		}
		writeSolid(patch.name, body);
	}
	for (const QString &part : order)
		writeSolid(part, facets.value(part));

	QSaveFile file(target);
	if (!file.open(QIODevice::WriteOnly) || file.write(output) != output.size() || !file.commit()) {
		*error = QStringLiteral("Cannot write %1.").arg(target);
		return false;
	}
	return true;
}

bool removeEmptyStlSolids(const QString &path, QString *error) {
	QFile input(path);
	if (!input.open(QIODevice::ReadOnly)) {
		*error = QStringLiteral("Cannot read %1.").arg(path);
		return false;
	}
	const QByteArray contents = input.readAll();
	input.close();
	if (isBinary(contents))
		return true;

	QByteArray output, block;
	bool inside = false, hasFacet = false, removed = false;
	for (const QByteArray &line : contents.split('\n')) {
		const QByteArray trimmed = line.trimmed();
		if (!inside && isSolidLine(trimmed)) {
			inside = true;
			hasFacet = false;
			block = line + '\n';
		} else if (inside) {
			block += line + '\n';
			hasFacet = hasFacet || trimmed.startsWith("facet");
			if (trimmed.startsWith("endsolid")) {
				inside = false;
				if (hasFacet)
					output += block;
				else
					removed = true;
			}
		} else if (!trimmed.isEmpty()) {
			output += line + '\n';
		}
	}
	if (inside)
		output += block;
	if (!removed)
		return true;

	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(output) != output.size() || !file.commit()) {
		*error = QStringLiteral("Cannot write %1.").arg(path);
		return false;
	}
	return true;
}
