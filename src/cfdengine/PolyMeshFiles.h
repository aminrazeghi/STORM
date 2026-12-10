#ifndef POLYMESHFILES_H
#define POLYMESHFILES_H

#include <QString>
#include <QStringList>

// What can be told of an OpenFOAM mesh from its files without reading it as a mesh
namespace PolyMeshFiles {

// The mesh directories of a case, relative to it: constant/polyMesh, or each
// processor*/constant/polyMesh when only those have one
QStringList meshDirectories(const QString &caseDirectory);

// A mesh directory's cell count: the nCells note in owner's header, which most meshers
// write, or else one more than the highest cell owner lists (cfMesh writes no note).
// ASCII or binary, 32- or 64-bit labels; 0 if owner cannot be read, or is compressed.
qint64 cells(const QString &polyMeshDirectory);
// The whole case's, over its processors when decomposed
qint64 caseCells(const QString &caseDirectory);

// The bytes in the files a reader goes through to show the mesh: points, faces, owner,
// neighbour, and boundary, compressed or not, over every mesh directory of the case
qint64 caseMeshBytes(const QString &caseDirectory);

// Renames a patch in the fields of a run's saved times (every time but 0, in the case and
// in each processor*), in a region's fields when region is set: each file's boundaryField
// entry from to to. Binary fields too, as their boundaryField's names are text. Refused,
// with nothing changed, where a field is compressed (.gz) or names the patch twice.
// Sets fieldsRenamed to the number of files changed.
bool renamePatchInTimes(const QString &caseDirectory, const QString &region, const QString &from, const QString &to,
                        int *fieldsRenamed, QString *error);

} // namespace PolyMeshFiles

#endif // POLYMESHFILES_H
