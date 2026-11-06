#ifndef VTMREADER_H
#define VTMREADER_H

#include <QString>
#include <QStringList>
#include <QVector>

/**
 * VtmPiece — one <DataSet> of a .vtm file, read into plain arrays. Points are x y z
 * triples; each cell is the connectivity between its offset and the previous one.
 */
struct VtmPiece {
	// The block it sits in, such as "patches", and the dataset's own name
	QString group;
	QString name;
	// Polys, or Lines for feature edges
	bool lines = false;
	QVector<float> points;
	QVector<int> connectivity;
	// Cumulative end index of each cell in connectivity
	QVector<int> offsets;
	// One value per cell, when the file has a "region" array
	QVector<int> regions;

	int pointCount() const { return points.size() / 3; }
	int cellCount() const { return offsets.size(); }
};

/**
 * Reads the .vtm file FMSToVTK writes, and the .vtp pieces it names. FMSToVTK names
 * those pieces relative to the directory it ran in, given as workingDirectory, not
 * to the .vtm. It writes each point as an OpenFOAM list, "(x y z) (x y z)", which
 * vtkXMLPolyDataReader rejects, so the parentheses are blanked before the XML is read.
 * Nothing on disk changes.
 *
 * Returns false and sets error if a file cannot be read or does not describe cells
 * over its own points; pieces read before the failure are not returned.
 */
bool readVtmPieces(const QString &vtmPath, const QString &workingDirectory, QVector<VtmPiece> *pieces,
                   QString *error);

#endif // !VTMREADER_H
