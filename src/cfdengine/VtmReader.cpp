#include "VtmReader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include <utility>

namespace {

// The numbers of a text node, split on any whitespace
QStringList tokens(const QString &text) {
	static const QRegularExpression space(QStringLiteral("\\s+"));
	return text.split(space, Qt::SkipEmptyParts);
}

// Reads one .vtp, with its parentheses blanked. Element names are tracked so each
// array is read by the element it sits in.
bool readPiece(const QString &path, VtmPiece &piece, QString *error) {
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		*error = QStringLiteral("Cannot read %1").arg(path);
		return false;
	}
	QByteArray text = file.readAll();
	text.replace('(', ' ');
	text.replace(')', ' ');

	QXmlStreamReader xml(text);
	QStringList stack;
	bool pointsRead = false;
	while (!xml.atEnd()) {
		xml.readNext();
		if (xml.isStartElement()) {
			const QString name = xml.name().toString();
			const QString parent = stack.isEmpty() ? QString() : stack.last();
			if (name == QLatin1String("DataArray")) {
				// readElementText consumes the closing tag, so no stack entry is made
				const QString arrayName = xml.attributes().value(QStringLiteral("Name")).toString();
				const QStringList values = tokens(xml.readElementText());
				if (parent == QLatin1String("Points") && !pointsRead) {
					pointsRead = true;
					piece.points.reserve(values.size());
					for (const QString &value : values)
						piece.points.append(value.toFloat());
				} else if ((parent == QLatin1String("Polys") || parent == QLatin1String("Lines")) &&
				           arrayName == QLatin1String("connectivity")) {
					piece.connectivity.clear();
					for (const QString &value : values)
						piece.connectivity.append(value.toInt());
				} else if ((parent == QLatin1String("Polys") || parent == QLatin1String("Lines")) &&
				           arrayName == QLatin1String("offsets")) {
					piece.offsets.clear();
					for (const QString &value : values)
						piece.offsets.append(value.toInt());
				} else if (parent == QLatin1String("CellData") && arrayName == QLatin1String("region")) {
					piece.regions.clear();
					for (const QString &value : values)
						piece.regions.append(value.toInt());
				}
				continue;
			}
			if (name == QLatin1String("Lines"))
				piece.lines = true;
			stack.append(name);
		} else if (xml.isEndElement()) {
			if (!stack.isEmpty())
				stack.removeLast();
		}
	}
	if (xml.hasError()) {
		*error = QStringLiteral("%1 is not valid XML: %2").arg(path, xml.errorString());
		return false;
	}

	// Every cell must end inside the points, or the piece cannot be drawn
	const int points = piece.pointCount();
	int start = 0;
	for (const int end : std::as_const(piece.offsets)) {
		if (end < start || end > piece.connectivity.size()) {
			*error = QStringLiteral("%1: the cell offsets do not match the connectivity").arg(path);
			return false;
		}
		start = end;
	}
	for (const int id : std::as_const(piece.connectivity)) {
		if (id < 0 || id >= points) {
			*error = QStringLiteral("%1: a cell refers to point %2 of %3").arg(path).arg(id).arg(points);
			return false;
		}
	}
	return true;
}

} // namespace

bool readVtmPieces(const QString &vtmPath, const QString &workingDirectory, QVector<VtmPiece> *pieces,
                   QString *error) {
	QFile file(vtmPath);
	if (!file.open(QIODevice::ReadOnly)) {
		*error = QStringLiteral("Cannot read %1").arg(vtmPath);
		return false;
	}
	const QDir directory(workingDirectory);
	QXmlStreamReader xml(&file);
	QStringList groups;
	QVector<VtmPiece> found;
	while (!xml.atEnd()) {
		xml.readNext();
		if (xml.isStartElement()) {
			const QString name = xml.name().toString();
			if (name == QLatin1String("Block")) {
				groups.append(xml.attributes().value(QStringLiteral("name")).toString());
			} else if (name == QLatin1String("DataSet")) {
				const QString file = xml.attributes().value(QStringLiteral("file")).toString();
				if (!file.isEmpty()) {
					VtmPiece piece;
					piece.group = groups.isEmpty() ? QString() : groups.last();
					piece.name = xml.attributes().value(QStringLiteral("name")).toString();
					if (!readPiece(directory.filePath(file), piece, error))
						return false;
					found.append(piece);
				}
			}
		} else if (xml.isEndElement() && xml.name() == QLatin1String("Block")) {
			if (!groups.isEmpty())
				groups.removeLast();
		}
	}
	if (xml.hasError()) {
		*error = QStringLiteral("%1 is not valid XML: %2").arg(vtmPath, xml.errorString());
		return false;
	}
	*pieces = found;
	return true;
}
