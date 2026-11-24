#ifndef INITIALIZATIONSURFACES_H
#define INITIALIZATIONSURFACES_H

#include "solvers/EffectiveCase.h"
#include "solvers/Issue.h"

#include <QString>
#include <QStringList>

#include <array>

/**
 * The project's STLs that a case's surface selectors read (setFields initialization and
 * topoSet zones): each is geometry/<name>.stl in the project, which export keeps, and the
 * case reads a copy of it (CaseFile::selectorSurface), which writing the case makes.
 * surfaceToCell takes as outside the cells reached from its outside point without
 * crossing the surface, so the surface must be closed and the point outside it.
 */
namespace InitializationSurfaces {

// The STLs, by name, that the case's surface selectors name
QStringList names(const EffectiveCase &effective);
// geometry/<name>.stl in a project
QString projectFile(const QString &projectDirectory, const QString &name);
// The STLs a project can initialise from: every STL in its geometry/, by name
QStringList available(const QString &projectDirectory);
// The middle of an STL file's bounding box and half its diagonal: what a surface selector
// moves and scales it about (Selector::handles); false for a file with no triangles
bool frame(const QString &file, std::array<double, 3> &centre, double &halfDiagonal);
// What would make a surface selector wrong: a missing file, an open surface, an outside
// point inside it
QList<Issue> check(const EffectiveCase &effective, const QString &projectDirectory);
// Copies each STL into the case, moved and scaled as its selector places it, where it
// differs (Selector::surfaceCopyName); returns false, with error, if one fails
bool copy(const EffectiveCase &effective, const QString &projectDirectory, const QString &caseDirectory, QString *error);

} // namespace InitializationSurfaces

#endif // !INITIALIZATIONSURFACES_H
