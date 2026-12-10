#include "Operations.h"
#include "../CadOrientation.h"
#include "../PolyMeshFiles.h"
#include "Snapshot.h"

#include "ProjectManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QFileInfo>
#include <QRegularExpression>

using namespace CasePaths;

namespace {

QString tr(const char *text) { return QCoreApplication::translate("Operation", text); }

QString stlPatchesOf(const QString &id) { return QStringLiteral("stlPatches/") + id; }

// The case's mesh, serial and decomposed, goes
bool removeMesh(const ProjectManager &project, QString *error) {
  const QDir project_(project.projectDirectory());
  QStringList paths = processorDirectories(project);
  paths.prepend(caseRelative(project, polyMesh));
  for (const QString &path : paths) {
    if (!FileTree::remove(project_.filePath(path))) {
      if (error)
        *error = tr("Cannot remove %1").arg(project_.filePath(path));
      return false;
    }
  }
  return true;
}

// The mesh of a step's copy becomes the case's
bool restoreStep(const ProjectManager &project, const QString &step, QString *error) {
  const QDir caseDirectory(project.caseDirectory());
  const QString copy = caseDirectory.filePath(meshSteps + QLatin1Char('/') + step + QLatin1Char('/') + polyMesh);
  if (!removeMesh(project, error))
    return false;
  if (!FileTree::copy(copy, caseDirectory.filePath(polyMesh))) {
    if (error)
      *error = tr("Cannot restore the mesh from %1").arg(copy);
    return false;
  }
  return true;
}

} // namespace

// ── Geometry ──

QString ImportStlOperation::label() const { return tr("Import STL %1").arg(param(QStringLiteral("id"))); }

QStringList ImportStlOperation::documentPaths(const ProjectManager &) const {
  return {QStringLiteral("geometry"), stlPatchesOf(param(QStringLiteral("id")))};
}

QStringList ImportStlOperation::copiedPaths(const ProjectManager &project) const {
  // The file it becomes, which replaces one of the same name and extension; one of
  // another extension stays on disk, unlisted
  QStringList paths{param(QStringLiteral("file"))};
  if (const QString listed = geometryFile(project, param(QStringLiteral("id"))); !listed.isEmpty())
    paths.append(listed);
  return paths;
}

QString StlFileOperation::label() const {
  const QString id = param(QStringLiteral("id"));
  const QString tool = param(QStringLiteral("tool"));
  if (tool == QLatin1String("scale"))
    return tr("Scale %1").arg(id);
  if (tool == QLatin1String("unit"))
    return tr("Set the unit of %1").arg(id);
  if (tool == QLatin1String("translate"))
    return tr("Translate %1").arg(id);
  if (tool == QLatin1String("rotate"))
    return tr("Rotate %1").arg(id);
  if (tool == QLatin1String("split"))
    return tr("Split %1 by angle").arg(id);
  if (tool == QLatin1String("clean"))
    return tr("Clean %1").arg(id);
  if (tool == QLatin1String("subset"))
    return tr("Subset %1").arg(id);
  return tr("Edit %1").arg(id);
}

QString StlFileOperation::tool() const {
  const QString tool = param(QStringLiteral("tool"));
  if (tool == QLatin1String("split") || tool == QLatin1String("clean") || tool == QLatin1String("subset"))
    return tool;
  return QStringLiteral("surfaces");
}

QStringList StlFileOperation::documentPaths(const ProjectManager &) const { return {stlPatchesOf(param(QStringLiteral("id")))}; }

QStringList StlFileOperation::copiedPaths(const ProjectManager &project) const {
  return {geometryFile(project, param(QStringLiteral("id")))};
}

QString RenameStlOperation::label() const {
  return tr("Rename %1 to %2").arg(param(QStringLiteral("id")), param(QStringLiteral("newId")));
}

QStringList RenameStlOperation::documentPaths(const ProjectManager &) const {
  return {QStringLiteral("geometry"), QStringLiteral("stlPatches"), QStringLiteral("snappyHexMesh/patchMesh"),
          QStringLiteral("snappyHexMesh/regions")};
}

QStringList RenameStlOperation::copiedPaths(const ProjectManager &project) const {
  const QString file = geometryFile(project, param(QStringLiteral("id")));
  const QFileInfo info(file);
  return {file, QDir::cleanPath(info.path() + QLatin1Char('/') + param(QStringLiteral("newId")) + QLatin1Char('.') + info.suffix())};
}

QString RenameStlPartOperation::label() const {
  return tr("Rename %1 to %2").arg(param(QStringLiteral("part")), param(QStringLiteral("newName")));
}

QStringList RenameStlPartOperation::documentPaths(const ProjectManager &) const {
  return {stlPatchesOf(param(QStringLiteral("id")))};
}

QStringList RenameStlPartOperation::copiedPaths(const ProjectManager &project) const {
  return {geometryFile(project, param(QStringLiteral("id")))};
}

QString ImportCadOperation::label() const { return tr("Import CAD %1").arg(param(QStringLiteral("id"))); }

QStringList ImportCadOperation::documentPaths(const ProjectManager &) const { return {QStringLiteral("cad")}; }

QStringList ImportCadOperation::copiedPaths(const ProjectManager &) const { return {param(QStringLiteral("file"))}; }

QString FluidDomainOperation::label() const { return tr("Extract the fluid domain of %1").arg(param(QStringLiteral("id"))); }

QStringList FluidDomainOperation::documentPaths(const ProjectManager &) const { return {QStringLiteral("cad")}; }

QStringList FluidDomainOperation::copiedPaths(const ProjectManager &) const {
  // ProjectManager::addFluidDomain's files
  const QString name = param(QStringLiteral("name"));
  return {QStringLiteral("geometry/") + name + QStringLiteral(".step"), QStringLiteral("geometry/") + name + QStringLiteral("_ports")};
}

QString ConvertCadOperation::label() const {
  QStringList ids;
  for (const QJsonValue &id : params().value(QStringLiteral("ids")).toArray())
    ids << id.toString();
  return tr("Convert %1 to STL").arg(ids.join(QStringLiteral(", ")));
}

QStringList ConvertCadOperation::documentPaths(const ProjectManager &) const {
  return {QStringLiteral("geometry"), QStringLiteral("stlPatches"), QStringLiteral("cad"),
          QStringLiteral("snappyHexMesh/location")};
}

QStringList ConvertCadOperation::copiedPaths(const ProjectManager &) const {
  QStringList paths;
  for (const QJsonValue &id : params().value(QStringLiteral("ids")).toArray())
    paths << QStringLiteral("geometry/") + id.toString() + QStringLiteral(".stl");
  return paths;
}

QString SplitGeometryOperation::label() const { return tr("Split %1 by a plane").arg(param(QStringLiteral("id"))); }

QStringList SplitGeometryOperation::documentPaths(const ProjectManager &) const {
  return {QStringLiteral("geometry"), QStringLiteral("stlPatches"), QStringLiteral("cad"), QStringLiteral("suppressed"),
          QStringLiteral("snappyHexMesh/location")};
}

QStringList SplitGeometryOperation::copiedPaths(const ProjectManager &) const {
  const QString name = param(QStringLiteral("name"));
  return {QStringLiteral("geometry/") + name + QStringLiteral(".stl"), QStringLiteral("geometry/") + name + QStringLiteral(".step"),
          QStringLiteral("geometry/") + name + QStringLiteral("_ports")};
}

QString ExtractBodiesOperation::label() const {
  const QJsonArray names = params().value(QStringLiteral("names")).toArray();
  if (!names.isEmpty())
    return tr("Add %1 bodies of %2 as parts").arg(names.size()).arg(param(QStringLiteral("id")));
  return tr("Add bodies of %1 as %2").arg(param(QStringLiteral("id")), param(QStringLiteral("name")));
}

QStringList ExtractBodiesOperation::documentPaths(const ProjectManager &) const {
  return {QStringLiteral("cad"), QStringLiteral("suppressed"), QStringLiteral("snappyHexMesh/regions")};
}

QStringList ExtractBodiesOperation::copiedPaths(const ProjectManager &) const {
  // Each body apart, or one part of them
  QStringList paths;
  for (const QJsonValue &name : params().value(QStringLiteral("names")).toArray())
    paths << QStringLiteral("geometry/") + name.toString() + QStringLiteral(".step");
  if (paths.isEmpty())
    paths << QStringLiteral("geometry/") + param(QStringLiteral("name")) + QStringLiteral(".step");
  return paths;
}

QString EditCadBodiesOperation::label() const {
  const int count = params().value(QStringLiteral("count")).toInt();
  if (param(QStringLiteral("action")) == QLatin1String("combine"))
    return tr("Combine %1 bodies of %2").arg(count).arg(param(QStringLiteral("id")));
  const QString id = param(QStringLiteral("id"));
  return count == 1 ? tr("Delete a body of %1").arg(id) : tr("Delete %1 bodies of %2").arg(count).arg(id);
}

QString TurnCadOperation::label() const {
  if (!param(QStringLiteral("about")).isEmpty())
    return tr("Turn %1 by %2° about %3")
        .arg(param(QStringLiteral("id")))
        .arg(params().value(QStringLiteral("degrees")).toInt())
        .arg(param(QStringLiteral("about")).toUpper());
  return tr("Turn %1 so its %2 is up").arg(param(QStringLiteral("id")), CadOrientation::describe(param(QStringLiteral("axis"))).section(QLatin1Char(' '), 0, 0));
}

QString StlPatchOperation::label() const {
  const QString action = param(QStringLiteral("action"));
  const QString name = param(QStringLiteral("name"));
  if (action == QLatin1String("create"))
    return tr("Create patch %1").arg(name);
  if (action == QLatin1String("rename"))
    return tr("Rename patch %1").arg(name);
  if (action == QLatin1String("type"))
    return tr("Change the type of %1").arg(name);
  return tr("Delete patch %1").arg(name);
}

QStringList StlPatchOperation::documentPaths(const ProjectManager &) const {
  return {stlPatchesOf(param(QStringLiteral("id"))), QStringLiteral("snappyHexMesh/patchMesh")};
}

// ── Meshing ──

QStringList MeshOperation::documentPaths(const ProjectManager &) const {
  return {QStringLiteral("meshMethod"), QStringLiteral("generatedFiles"), QStringLiteral("importedMesh")};
}

// The dictionaries it writes; the mesh itself is not kept
QStringList MeshOperation::copiedPaths(const ProjectManager &project) const { return {caseRelative(project, QStringLiteral("system"))}; }

QString BlockMeshOperation::label() const { return tr("Generate the background mesh"); }

bool BlockMeshOperation::afterRestore(ProjectManager &project, QString *error) const { return removeMesh(project, error); }

QString SnappyOperation::label() const { return tr("Generate with snappyHexMesh"); }

bool SnappyOperation::afterRestore(ProjectManager &project, QString *error) const {
  // The run keeps the block it started from
  const QDir caseDirectory(project.caseDirectory());
  if (!QDir(caseDirectory.filePath(meshSteps + QLatin1Char('/') + stepNames.first())).exists())
    return removeMesh(project, error);
  if (!restoreStep(project, stepNames.first(), error))
    return false;
  project.setMeshMethod(QStringLiteral("blockMesh"));
  return project.saveProject();
}

QString SnappyStepOperation::label() const {
  static const QStringList labels = {tr("Block Mesh step"), tr("Castellate step"), tr("Snap step"), tr("Add Layers step")};
  const int index = stepIndex();
  return index >= 0 ? labels[index] : tr("snappyHexMesh step");
}

int SnappyStepOperation::stepIndex() const { return stepNames.indexOf(param(QStringLiteral("step"))); }

bool SnappyStepOperation::supersedes(const Operation &earlier) const {
  const auto *step = dynamic_cast<const SnappyStepOperation *>(&earlier);
  return step && step->stepIndex() >= stepIndex();
}

// The copies of this step and those after it, which the step deletes before it runs
QStringList SnappyStepOperation::movedPaths(const ProjectManager &project) const {
  QStringList paths;
  for (int i = qMax(0, stepIndex()); i < stepNames.size(); ++i)
    paths.append(caseRelative(project, meshSteps + QLatin1Char('/') + stepNames[i]));
  return paths;
}

bool SnappyStepOperation::afterRestore(ProjectManager &project, QString *error) const {
  // The latest step whose copy is there again is the mesh
  const QDir caseDirectory(project.caseDirectory());
  for (int i = stepNames.size() - 1; i >= 0; --i) {
    if (QDir(caseDirectory.filePath(meshSteps + QLatin1Char('/') + stepNames[i])).exists())
      return restoreStep(project, stepNames[i], error);
  }
  return removeMesh(project, error);
}

QString MergeStepsOperation::label() const { return tr("Merge the steps"); }

QStringList MergeStepsOperation::movedPaths(const ProjectManager &project) const {
  QStringList paths;
  for (const QString &step : stepNames.mid(1))
    paths.append(caseRelative(project, meshSteps + QLatin1Char('/') + step));
  return paths;
}

QString CfMeshOperation::label() const { return tr("Generate with cfMesh"); }

bool CfMeshOperation::afterRestore(ProjectManager &project, QString *error) const { return removeMesh(project, error); }

QString ImproveMeshOperation::label() const { return tr("Improve the mesh quality"); }

QStringList ImproveMeshOperation::copiedPaths(const ProjectManager &project) const { return {caseRelative(project, polyMesh)}; }

// It removes them, as the mesh changes
QStringList ImproveMeshOperation::movedPaths(const ProjectManager &project) const { return {caseRelative(project, meshSteps)}; }

QString ImportMeshOperation::label() const { return tr("Import mesh %1").arg(param(QStringLiteral("file"))); }

bool ImportMeshOperation::afterRestore(ProjectManager &project, QString *error) const { return removeMesh(project, error); }

QString RenumberMeshOperation::label() const { return tr("Renumber the mesh"); }

QStringList RenumberMeshOperation::copiedPaths(const ProjectManager &project) const {
  QStringList paths = processorDirectories(project);
  paths.prepend(caseRelative(project, polyMesh));
  return paths;
}

QString ReconstructOperation::label() const { return tr("Reconstruct the mesh"); }

// The serial mesh it writes, and the decomposed one it deletes
QStringList ReconstructOperation::copiedPaths(const ProjectManager &project) const {
  QStringList paths = processorDirectories(project);
  paths.prepend(caseRelative(project, polyMesh));
  return paths;
}

QString DeleteMeshOperation::label() const { return tr("Delete the mesh"); }

QStringList DeleteMeshOperation::movedPaths(const ProjectManager &project) const {
  QStringList paths = processorDirectories(project);
  paths.prepend(caseRelative(project, meshSteps));
  paths.prepend(caseRelative(project, polyMesh));
  return paths;
}

QString MergePatchesOperation::label() const { return tr("Merge mesh patches"); }

QStringList MergePatchesOperation::documentPaths(const ProjectManager &project) const {
  return MeshOperation::documentPaths(project) << QStringLiteral("snappyHexMesh/patchMerges") << QStringLiteral("snappyHexMesh/mergeSmallWalls");
}

// Every region's mesh, as which regions a merge changes is known only once begun
QStringList MergePatchesOperation::copiedPaths(const ProjectManager &project) const {
  QStringList paths = MeshOperation::copiedPaths(project);
  const QDir projectDirectory(project.projectDirectory());
  QStringList places = processorDirectories(project); // relative to the project
  if (places.isEmpty())
    places << caseRelative(project);
  for (const QString &place : std::as_const(places)) {
    const QString constant = place + QStringLiteral("/constant");
    for (const QString &name : QDir(projectDirectory.filePath(constant)).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
      const QString mesh = constant + QLatin1Char('/') + name + QStringLiteral("/polyMesh");
      if (projectDirectory.exists(mesh + QStringLiteral("/cellRegionAddressing")))
        paths << mesh;
    }
  }
  return paths;
}

QString RenameMeshPatchOperation::label() const {
  return tr("Rename mesh patch %1 to %2").arg(param(QStringLiteral("name")), param(QStringLiteral("newName")));
}

QStringList RenameMeshPatchOperation::copiedPaths(const ProjectManager &project) const {
  // A split mesh's patch, <region>/<patch>, is in that region's mesh
  const QString name = param(QStringLiteral("name"));
  const QString mesh = name.contains(QLatin1Char('/'))
                           ? QStringLiteral("constant/") + name.section(QLatin1Char('/'), 0, 0) + QStringLiteral("/polyMesh")
                           : polyMesh;
  QStringList paths{caseRelative(project, mesh + QStringLiteral("/boundary"))};
  for (const QString &processor : processorDirectories(project))
    paths.append(processor + QLatin1Char('/') + mesh + QStringLiteral("/boundary"));
  return paths;
}

bool RenameMeshPatchOperation::afterRestore(ProjectManager &project, QString *error) const {
  const QString name = param(QStringLiteral("name"));
  const QString region = name.contains(QLatin1Char('/')) ? name.section(QLatin1Char('/'), 0, 0) : QString();
  const QString from = region.isEmpty() ? name : name.section(QLatin1Char('/'), 1);
  // As the rename read it: "<region>/<name>" or the name alone
  QString to = param(QStringLiteral("newName")).trimmed();
  if (!region.isEmpty() && to.startsWith(region + QLatin1Char('/')))
    to = to.mid(region.size() + 1);
  return PolyMeshFiles::renamePatchInTimes(project.caseDirectory(), region, to, from, nullptr, error);
}

// ── Feature edges ──

QString FeatureEdgesOperation::label() const { return tr("Extract feature edges"); }

QStringList FeatureEdgesOperation::copiedPaths(const ProjectManager &project) const {
  return {caseRelative(project, QStringLiteral("featureEdges"))};
}

// ── The run ──

QString WriteCaseOperation::label() const { return tr("Write the case"); }

QStringList WriteCaseOperation::copiedPaths(const ProjectManager &project) const {
  QStringList paths;
  for (const QJsonValue &file : m_params.value(QStringLiteral("files")).toArray())
    paths << caseRelative(project, file.toString());
  return paths;
}

QString SolveOperation::label() const { return tr("Run the solver"); }

QString SolveOperation::undoWarning() const {
  return tr("Undoing the run deletes its solution: every time directory but 0, in the case and in processor*.");
}

bool SolveOperation::afterRestore(ProjectManager &project, QString *error) const {
  static const QRegularExpression time(QStringLiteral("^[0-9.eE+-]+$"));
  QStringList directories{project.caseDirectory()};
  for (const QString &processor : processorDirectories(project))
    directories.append(QDir(project.projectDirectory()).filePath(processor));
  for (const QString &directory : directories) {
    for (const QString &name : QDir(directory).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
      bool number = false;
      const double value = name.toDouble(&number);
      if (!number || !time.match(name).hasMatch() || value == 0)
        continue;
      if (!FileTree::remove(QDir(directory).filePath(name))) {
        if (error)
          *error = tr("Cannot remove %1").arg(QDir(directory).filePath(name));
        return false;
      }
    }
  }
  return true;
}
