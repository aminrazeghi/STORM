#ifndef STLFILE_H
#define STLFILE_H

#include "CaseModel.h"

#include <QString>
#include <QStringList>
#include <QVector>

/**
 * What an STL file holds, as OpenFOAM's tools and the viewport see it. A part is a
 * named solid. A part whose triangles are not together in the file is written as
 * several blocks of one name.
 */

// The name of each solid block, in the file's order. A file with no names, which
// includes every binary STL, has one part of this name.
extern const QString kUnnamedStlPart;
QStringList stlBlockNames(const QString &path);
// Each part once, in the order they first appear
QStringList stlPartNames(const QString &path);

// Writes source to target with each patch's parts as one solid of the patch's name,
// followed by every other part under its own name, so no triangle is lost. Target is
// always ASCII. Returns false and sets error on failure, or if a patch has no
// triangles in the file.
bool writeStlWithPatches(const QString &source, const QString &target, const QVector<StlPatch> &patches, QString *error);

// Whether the whole file, every solid together, is a closed surface: each edge shared
// by exactly two triangles, which run opposite ways along it. Zero triangles, or a
// file that cannot be read, is not closed.
struct StlClosure {
  int solids = 0;           // parts, as stlPartNames counts them
  int triangles = 0;
  int openEdges = 0;        // used by one triangle
  int nonManifoldEdges = 0; // used by three or more
  int misorientedEdges = 0; // used twice in the same direction, so one face is turned
  bool closed() const { return triangles > 0 && openEdges == 0 && nonManifoldEdges == 0 && misorientedEdges == 0; }
};
StlClosure stlClosure(const QString &path);
// Rewrites an ASCII file without its solids that have no triangles, which
// surfaceSubset leaves for each part it removed. A binary file is left as it is.
// Returns false and sets error if the file cannot be read or written.
bool removeEmptyStlSolids(const QString &path, QString *error);
// Renames every block of the part from in an ASCII file, on its solid and endsolid
// lines. Returns false and sets error if the file is binary, has no such part, or
// cannot be read or written.
bool renameStlSolid(const QString &path, const QString &from, const QString &to, QString *error);

#endif // !STLFILE_H
