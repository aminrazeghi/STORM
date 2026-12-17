#ifndef PARAMETERFILE_H
#define PARAMETERFILE_H

#include <QStringList>

class ProjectManager;

/**
 * ParameterFile — system/caseParameters edited outside STORM, taken into the project before
 * the case or a mesh's dictionaries are written again.
 */
namespace ParameterFile {

// Takes the edits in and saves the project, saying what changed in changes and the Console.
// False if the file has lines STORM cannot read, which writing it would lose.
bool adoptEdits(ProjectManager &project, QStringList *changes = nullptr);

} // namespace ParameterFile

#endif // !PARAMETERFILE_H
