#ifndef STLFILE_H
#define STLFILE_H

#include "CaseModel.h"

#include <QString>
#include <QStringList>
#include <QVector>

#include <array>

/**
 * What an STL file holds, as OpenFOAM's tools and the viewport see it. A part is a
 * named solid. A part whose triangles are not together in the file is written as
 * several blocks of one name.
 */

// The name of each solid block, in the file's order. A file with no names, which
// includes every binary STL, has one part of this name.
extern const QString kUnnamedStlPart;
QStringList stlBlockNames(const QString &path);
// Whether the file is a binary STL, by its header's triangle count and its size: a
// binary file's header may start with "solid", which OpenFOAM then reads as ASCII and
// fails on. Reads only the header.
bool isBinaryStl(const QString &path);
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
// Whether a point is inside a closed STL, by the parity of a ray's crossings; false for a
// file that cannot be read. Meaningful only where stlClosure says it is closed.
bool stlContains(const QString &path, const std::array<double, 3> &point);
// A point well inside a closed STL, the farthest from its surface of a 7 × 7 × 7 grid over
// its bounding box (off its middle and round fractions) and of the middles across the solid
// from its 64 largest triangles (for thin shapes: a tube's wall, a plate); false when none
// is inside (the file cannot be read)
bool stlInteriorPoint(const QString &path, std::array<double, 3> &point);
// How thin the shape is: the distance across it, along each sampled triangle's normal
// (its 64 largest and 64 more spread over the file), to the nearest surface either way, a
// tenth of the way up from the smallest; 0 when nothing could be measured. A tube bundle's
// wall, or the gap between two plates
double stlThickness(const QString &path);
// The corners of a file's bounding box; false for a file with no triangles or that
// cannot be read
bool stlBounds(const QString &path, std::array<double, 3> &min, std::array<double, 3> &max);
// The file with each point p moved to centre + scale (p - centre) + translate, as one
// ASCII solid of this name with each facet's normal; empty for a file with no triangles
QByteArray placedStl(const QString &path, const std::array<double, 3> &centre, double scale,
                     const std::array<double, 3> &translate, const QString &solid);
// Rewrites an ASCII file without its solids that have no triangles, which
// surfaceSubset leaves for each part it removed. A binary file is left as it is.
// Returns false and sets error if the file cannot be read or written.
bool removeEmptyStlSolids(const QString &path, QString *error);
// Renames every block of the part from in an ASCII file, on its solid and endsolid
// lines. Returns false and sets error if the file is binary, has no such part, or
// cannot be read or written.
bool renameStlSolid(const QString &path, const QString &from, const QString &to, QString *error);

#endif // !STLFILE_H
