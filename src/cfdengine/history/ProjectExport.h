#ifndef PROJECTEXPORT_H
#define PROJECTEXPORT_H

#include "History.h"

#include <QString>
#include <QVariantMap>

#include <memory>
#include <vector>

class ProjectManager;

/**
 * ProjectExport — the project as a folder to run elsewhere, such as on a cluster:
 *
 *   <folder>/<name>-hpc/
 *   ├── Allrun       the OpenFOAM commands Ryujin ran, in order, logged to case/logs/
 *   ├── Allclean     removes what Allrun makes
 *   ├── README.txt   what is in it, and what it could not repeat
 *   ├── geometry/    the project's STLs as they are now
 *   ├── recorded/    dictionaries as earlier commands read them, by hash
 *   └── case/        the case without its mesh (unless included), logs, results,
 *                    processor*, or Ryujin's copies of mesh steps
 *
 * The Geometry tab's operations are not in Allrun, as some are not OpenFOAM's: the
 * final STLs are exported instead. Of each chain (the mesh, the feature edges) only
 * the operations since the last that started it over count, so a project meshed
 * three times runs the last mesh's commands.
 */
namespace ProjectExport {

// The operations whose commands Allrun runs, in order
std::vector<const History::Entry *> effectiveEntries(const std::vector<std::unique_ptr<History::Entry>> &entries);

// {meshReproducible, hasMesh, includeMeshSuggested, commands, notes}
QVariantMap summary(const History &history, const ProjectManager &project, bool includeMesh);
QString script(const History &history, const ProjectManager &project, bool includeMesh);
// Writes <folder>/<project name>-hpc, which must not exist yet
bool write(const History &history, const ProjectManager &project, const QString &folder, bool includeMesh, QString *written,
           QString *error);

} // namespace ProjectExport

#endif // !PROJECTEXPORT_H
