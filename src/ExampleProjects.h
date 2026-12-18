#ifndef EXAMPLEPROJECTS_H
#define EXAMPLEPROJECTS_H

#include <QJsonObject>
#include <QString>
#include <QVariantList>

// The example projects bundled under :/storm/examples (the repository's examples/),
// one folder each: example.json, preview.png, project.json, case/ (the OpenFOAM case as it
// starts), and optionally geometry/ (its STLs, or OBJs that become STLs)
namespace ExampleProjects {

inline constexpr char kRoot[] = ":/storm/examples";

// Each example as {id, title, description, source, mesh, meshProcessors, solverProcessors
// (the counts it was set up with), preview (a URL)}, by title
QVariantList list(const QString &root = QString::fromLatin1(kRoot));
// The example's folder, or an empty string if there is no such example
QString folder(const QString &id, const QString &root = QString::fromLatin1(kRoot));
// How the example's mesh is made: "snappyHexMesh" (STORM's, from the settings and STLs of
// its project), "import" (a mesh file or blockMeshDict in its case, brought in by Import
// Mesh: meshImport), or empty
QString meshMethod(const QString &id, const QString &root = QString::fromLatin1(kRoot));
// An "import" example's mesh: {format (a MeshImport format), file (relative to the
// case), scale}, from example.json's meshImport; empty for another example
QVariantMap meshImport(const QString &id, const QString &root = QString::fromLatin1(kRoot));
// The project settings the example starts with (project.json: entries of a .storm file,
// such as solver and physics), or an empty object
QJsonObject projectSettings(const QString &exampleFolder);
// <id>, or <id>_2, _3, ... where <parentDir>/<id> is taken
QString freeName(const QString &parentDir, const QString &id);
// Copies the example's geometry/ (the STLs its project.json lists) into projectDirectory's,
// writable, an OBJ as the STL of its name (a solid per group); an example without one
// copies nothing
bool copyGeometry(const QString &exampleFolder, const QString &projectDirectory, QString *error);
// Copies the example's case/ into caseDirectory, writable, replacing what is there, and
// 0.orig/ to 0/ where 0/ has no field yet
bool copyCase(const QString &exampleFolder, const QString &caseDirectory, QString *error);

} // namespace ExampleProjects

#endif // EXAMPLEPROJECTS_H
