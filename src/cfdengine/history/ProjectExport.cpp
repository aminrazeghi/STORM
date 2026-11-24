#include "ProjectExport.h"

#include "ProjectManager.h"
#include "cfdengine/RyujinBanner.h"
#include "cfdengine/solvers/Command.h"
#include "cfdengine/solvers/ICaseLayout.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>

#include <functional>

namespace {

QString tr(const char *text) { return QCoreApplication::translate("ProjectExport", text); }

const QString kMeshChain = QStringLiteral("mesh");
const QString kRecorded = QStringLiteral("recorded");

QString quoted(const QString &argument) {
  static const QRegularExpression plain(QStringLiteral("^[A-Za-z0-9_./=:,+@%-]+$"));
  if (plain.match(argument).hasMatch())
    return argument;
  QString escaped = argument;
  escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
  return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

bool isTimeDirectory(const QString &name) {
  static const QRegularExpression time(QStringLiteral("^[0-9][0-9.eE+-]*$"));
  return time.match(name).hasMatch() && name != QLatin1String("0");
}

bool hasMesh(const ProjectManager &project) {
  const QDir caseDirectory(project.caseDirectory());
  if (QFile::exists(caseDirectory.filePath(CasePaths::polyMesh + QStringLiteral("/boundary"))))
    return true;
  for (const QString &processor : caseDirectory.entryList({QStringLiteral("processor*")}, QDir::Dirs | QDir::NoDotAndDotDot)) {
    if (QFile::exists(caseDirectory.filePath(processor + QLatin1Char('/') + CasePaths::polyMesh + QStringLiteral("/boundary"))))
      return true;
  }
  return false;
}

// Each file of the case's system/ now, by its path in the case, as a hash
QMap<QString, QString> currentFiles(const ProjectManager &project) {
  QMap<QString, QString> files;
  const QDir caseDirectory(project.caseDirectory());
  QDirIterator it(caseDirectory.filePath(QStringLiteral("system")), QDir::Files, QDirIterator::Subdirectories);
  while (it.hasNext()) {
    const QString path = it.next();
    QFile file(path);
    if (file.open(QIODevice::ReadOnly))
      files.insert(caseDirectory.relativeFilePath(path),
                   QString::fromLatin1(QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex()));
  }
  return files;
}

struct MeshState {
  bool exists = false;
  bool reproducible = true;
  QString reason;
};

MeshState meshState(const std::vector<const History::Entry *> &effective, const ProjectManager &project) {
  MeshState state;
  state.exists = hasMesh(project);
  if (!state.exists)
    return state;
  std::vector<const History::Entry *> chain;
  for (const History::Entry *entry : effective) {
    if (entry->operation->chain() == kMeshChain)
      chain.push_back(entry);
  }
  if (chain.empty() || !chain.front()->operation->resetsChain()) {
    state.reproducible = false;
    state.reason = tr("The mesh was made before Ryujin recorded the commands it runs.");
    return state;
  }
  for (const History::Entry *entry : chain) {
    if (!entry->operation->reproducible()) {
      state.reproducible = false;
      state.reason = entry->operation->kind() == QLatin1String("importMesh")
                         ? tr("The mesh was imported from a file outside the project.")
                         : tr("%1 was done by Ryujin itself, which no command repeats.").arg(entry->operation->label());
      return state;
    }
  }
  return state;
}

QString buildScript(const History &history, const ProjectManager &project, bool includeMesh, QStringList *recorded) {
  const std::vector<const History::Entry *> effective = ProjectExport::effectiveEntries(history.entries());
  QString foamVersion;
  for (const History::Entry *entry : effective) {
    if (!entry->foamVersion.isEmpty())
      foamVersion = entry->foamVersion;
  }
  const MeshState mesh = meshState(effective, project);

  QStringList lines;
  lines << QStringLiteral("#!/bin/bash") << ryujinBanner(QStringLiteral("# ")) << QStringLiteral("#")
        << QStringLiteral("# Allrun: the OpenFOAM commands Ryujin ran on project %1, in order.").arg(project.projectName())
        << QStringLiteral("# Written %1%2.")
               .arg(QDateTime::currentDateTime().toString(Qt::ISODate),
                    foamVersion.isEmpty() ? QString() : QStringLiteral(", recorded with OpenFOAM %1").arg(foamVersion))
        << QStringLiteral("#")
        << QStringLiteral("# Load OpenFOAM first, for example:")
        << QStringLiteral("#   source /usr/lib/openfoam/openfoam2606/etc/bashrc")
        << QStringLiteral("# Parallel steps start with $MPIRUN and the process count: mpirun -np by default;")
        << QStringLiteral("# on a cluster, for example, MPIRUN=\"srun -n\" ./Allrun")
        << QString()
        << QStringLiteral("cd \"${0%/*}/case\" || exit 1")
        << QStringLiteral("set -e")
        << QStringLiteral("mkdir -p logs")
        << QStringLiteral("step=0")
        << QStringLiteral("run() {")
        << QStringLiteral("    step=$((step + 1))")
        << QStringLiteral("    local file; file=$(printf 'logs/%02d-%s.log' \"$step\" \"$1\")")
        << QStringLiteral("    echo \"Running $* (log: $file)\"")
        << QStringLiteral("    \"$@\" > \"$file\" 2>&1")
        << QStringLiteral("}")
        << QStringLiteral("runParallel() {")
        << QStringLiteral("    local processes=$1; shift")
        << QStringLiteral("    step=$((step + 1))")
        << QStringLiteral("    local file; file=$(printf 'logs/%02d-%s.log' \"$step\" \"$1\")")
        << QStringLiteral("    echo \"Running $* on $processes processes (log: $file)\"")
        << QStringLiteral("    ${MPIRUN:-mpirun -np} \"$processes\" \"$@\" > \"$file\" 2>&1")
        << QStringLiteral("}");

  if (mesh.exists && !mesh.reproducible)
    lines << QString()
          << (includeMesh ? QStringLiteral("# NOTE: %1 These commands do not make it: keep the included mesh.").arg(mesh.reason)
                          : QStringLiteral("# NOTE: %1 These commands do not make it; export with the mesh included.").arg(mesh.reason));
  else if (mesh.exists && includeMesh)
    lines << QString() << QStringLiteral("# NOTE: the mesh is included, and the meshing commands below make it again, replacing it.")
          << QStringLiteral("#       To run on the included mesh, comment them out.");

  QMap<QString, QString> state = currentFiles(project);
  bool any = false;
  for (const History::Entry *entry : effective) {
    const Operation &operation = *entry->operation;
    if (operation.commands.isEmpty())
      continue;
    // Every command runs, meshing too, whether or not the mesh is included, so the
    // mesh can be made elsewhere, finer or without copying it; only one from outside
    // the project, or done by Ryujin itself, would not run as it did
    const bool skipped = !operation.reproducible();
    const QString prefix = skipped ? QStringLiteral("# ") : QString();
    const QString why = skipped ? tr(" (not run: it cannot be repeated from the export)") : QString();
    lines << QString() << QStringLiteral("# %1%2").arg(operation.label(), why);
    for (const RecordedCommand &command : operation.commands) {
      // The dictionaries as this command read them, where they differ
      for (auto it = command.files.cbegin(); it != command.files.cend(); ++it) {
        if (skipped || state.value(it.key()) == it.value())
          continue;
        lines << QStringLiteral("cp ../%1/%2 %3").arg(kRecorded, it.value(), quoted(it.key()));
        state.insert(it.key(), it.value());
        if (recorded && !recorded->contains(it.value()))
          recorded->append(it.value());
      }
      // Ryujin's own copy of 0.orig to 0, before the steps that rewrite 0: on a mesh
      // made again (finer, elsewhere) they start from fields that fit it
      if (command.program == Command::restoreInitialFields()) {
        lines << prefix + QStringLiteral("echo \"Copying 0.orig to 0\"") << prefix + QStringLiteral("rm -rf 0 && cp -r 0.orig 0");
        any = true;
        continue;
      }
      QStringList words;
      for (const QString &argument : command.arguments)
        words << quoted(argument);
      const QString arguments = words.isEmpty() ? QString() : QLatin1Char(' ') + words.join(QLatin1Char(' '));
      if (command.processors > 1)
        lines << prefix + QStringLiteral("runParallel %1 %2%3").arg(command.processors).arg(quoted(command.program), arguments);
      else
        lines << prefix + QStringLiteral("run %1%2").arg(quoted(command.program), arguments);
      any = true;
    }
  }
  if (!any)
    lines << QString() << QStringLiteral("# Ryujin has recorded no OpenFOAM commands for this project yet.");
  lines << QString() << QStringLiteral("echo \"Done\"") << QString();
  return lines.join(QLatin1Char('\n'));
}

bool writeText(const QString &path, const QString &text, bool executable, QString *error) {
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0 || !file.commit()) {
    if (error)
      *error = tr("Cannot write %1").arg(path);
    return false;
  }
  if (executable)
    QFile::setPermissions(path, QFile::permissions(path) | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther);
  return true;
}

// Copies a directory, leaving out what skip, given a path relative to it, refuses
bool copyFiltered(const QString &from, const QString &to, const QString &relative,
                  const std::function<bool(const QString &)> &skip) {
  if (!QDir().mkpath(to))
    return false;
  for (const QFileInfo &entry : QDir(from).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden)) {
    const QString path = relative.isEmpty() ? entry.fileName() : relative + QLatin1Char('/') + entry.fileName();
    if (skip(path))
      continue;
    const QString target = QDir(to).filePath(entry.fileName());
    if (entry.isDir() ? !copyFiltered(entry.filePath(), target, path, skip) : !QFile::copy(entry.filePath(), target))
      return false;
  }
  return true;
}

} // namespace

namespace ProjectExport {

std::vector<const History::Entry *> effectiveEntries(const std::vector<std::unique_ptr<History::Entry>> &entries) {
  QMap<QString, std::vector<const History::Entry *>> chains;
  for (const auto &entry : entries) {
    const Operation &operation = *entry->operation;
    if (operation.chain().isEmpty() || entry->failed)
      continue;
    std::vector<const History::Entry *> &chain = chains[operation.chain()];
    if (operation.resetsChain()) {
      chain.clear();
    } else {
      const auto moot = std::find_if(chain.begin(), chain.end(),
                                     [&](const History::Entry *earlier) { return operation.supersedes(*earlier->operation); });
      chain.erase(moot, chain.end());
    }
    chain.push_back(entry.get());
  }
  std::vector<const History::Entry *> effective;
  for (const auto &chain : std::as_const(chains))
    effective.insert(effective.end(), chain.begin(), chain.end());
  std::sort(effective.begin(), effective.end(),
            [](const History::Entry *a, const History::Entry *b) { return a->sequence < b->sequence; });
  return effective;
}

QVariantMap summary(const History &history, const ProjectManager &project, bool includeMesh) {
  const std::vector<const History::Entry *> effective = effectiveEntries(history.entries());
  const MeshState mesh = meshState(effective, project);
  int commands = 0;
  for (const History::Entry *entry : effective) {
    if (entry->operation->reproducible())
      commands += int(entry->operation->commands.size());
  }
  QStringList notes;
  if (mesh.exists && !mesh.reproducible)
    notes << mesh.reason + QLatin1Char(' ') + tr("Include the mesh to run the case elsewhere.");
  if (!mesh.exists)
    notes << tr("The case has no mesh yet.");
  return {{QStringLiteral("hasMesh"), mesh.exists},
          {QStringLiteral("meshReproducible"), mesh.reproducible},
          {QStringLiteral("includeMeshSuggested"), mesh.exists && !mesh.reproducible},
          {QStringLiteral("commands"), commands},
          {QStringLiteral("notes"), notes}};
}

QString script(const History &history, const ProjectManager &project, bool includeMesh) {
  return buildScript(history, project, includeMesh, nullptr);
}

bool write(const History &history, const ProjectManager &project, const QString &folder, bool includeMesh, QString *written,
           QString *error) {
  const auto fail = [&](const QString &message) {
    if (error)
      *error = message;
    return false;
  };
  if (!project.hasCase())
    return fail(tr("The project has no OpenFOAM case to export."));
  if (folder.isEmpty() || !QFileInfo(folder).isDir())
    return fail(tr("Choose an existing folder to export into."));
  // Not <name>: the folder may be the one the project itself is in
  const QDir root(QDir(folder).filePath(project.projectName() + QStringLiteral("-hpc")));
  if (root.exists())
    return fail(tr("%1 exists already. Choose another folder, or remove it first.").arg(root.path()));

  QStringList recorded;
  const QString allrun = buildScript(history, project, includeMesh, &recorded);

  // The case, without what Allrun makes or what only Ryujin uses
  const auto skip = [includeMesh](const QString &path) {
    const QString top = path.section(QLatin1Char('/'), 0, 0);
    if (path == QLatin1String("logs") || path == CasePaths::meshSteps || path == QLatin1String(".ryujin") ||
        path == QLatin1String("constant/polyMesh.beforeImport") || isTimeDirectory(path) ||
        QFileInfo(path).fileName().startsWith(QLatin1String("stlEditing")))
      return true;
    if (!includeMesh && (path == CasePaths::polyMesh || (path == top && top.startsWith(QLatin1String("processor")))))
      return true;
    // Results in processor*, when the mesh is included
    if (top.startsWith(QLatin1String("processor")) && path.count(QLatin1Char('/')) == 1 && isTimeDirectory(path.section(QLatin1Char('/'), 1)))
      return true;
    return false;
  };
  if (!copyFiltered(project.caseDirectory(), root.filePath(QStringLiteral("case")), {}, skip)) {
    QDir(root).removeRecursively();
    return fail(tr("Cannot copy the case to %1").arg(root.filePath(QStringLiteral("case"))));
  }

  // The STLs as they are now: the Geometry tab's operations are not in Allrun
  if (!root.mkpath(QStringLiteral("geometry")))
    return fail(tr("Cannot create %1").arg(root.filePath(QStringLiteral("geometry"))));
  for (const QString &file : project.geometryFiles()) {
    if (!QFile::copy(file, root.filePath(QStringLiteral("geometry/") + QFileInfo(file).fileName())))
      return fail(tr("Cannot copy %1").arg(file));
  }

  if (!recorded.isEmpty() && !root.mkpath(kRecorded))
    return fail(tr("Cannot create %1").arg(root.filePath(kRecorded)));
  for (const QString &hash : std::as_const(recorded)) {
    if (!QFile::copy(history.storedFile(hash), root.filePath(kRecorded + QLatin1Char('/') + hash)))
      return fail(tr("Cannot copy a recorded dictionary: %1").arg(history.storedFile(hash)));
  }

  QStringList clean{QStringLiteral("#!/bin/bash")};
  clean << ryujinBanner(QStringLiteral("# ")) << QStringLiteral("#") << QStringLiteral("# Allclean: removes what Allrun makes")
        << QStringLiteral("cd \"${0%/*}/case\" || exit 1") << QStringLiteral("rm -rf logs");
  if (!includeMesh)
    clean << QStringLiteral("rm -rf constant/polyMesh processor*");
  // The starting fields as written, where setFields or potentialFoam rewrote 0
  if (QFileInfo(QDir(project.caseDirectory()).filePath(CaseFile::originalInitialTime())).isDir())
    clean << QStringLiteral("rm -rf 0 && cp -r 0.orig 0");
  clean << QString();

  const QVariantMap info = summary(history, project, includeMesh);
  QStringList readme = ryujinBanner();
  readme << QString() << QStringList{
      tr("%1, exported by Ryujin on %2.").arg(project.projectName(), QDateTime::currentDateTime().toString(Qt::ISODate)), QString(),
      tr("Allrun     the OpenFOAM commands Ryujin ran, in order; each logs to case/logs/."),
      tr("           Load OpenFOAM first. Parallel steps use $MPIRUN (default: mpirun -np)."),
      tr("Allclean   removes what Allrun makes."),
      tr("case/      the OpenFOAM case: system/, constant/ (with triSurface/, the STLs it meshes), 0/ if any."),
      tr("geometry/  the project's STLs as they are now. Ryujin's Geometry tab edits are not in"),
      tr("           Allrun, as some are not OpenFOAM's; these are their result."),
      tr("recorded/  dictionaries as earlier commands read them, which Allrun copies into place before"),
      tr("           each, such as snappyHexMeshDict for each of separate snappyHexMesh steps."),
      QString(),
      includeMesh ? tr("The mesh is included (constant/polyMesh or processor*). Allrun still makes it again, replacing it;\n"
                       "comment out its meshing commands to run on the included mesh.")
                  : tr("The mesh is not included: Allrun makes it.")};
  for (const QVariant &note : info.value(QStringLiteral("notes")).toList())
    readme << note.toString();
  readme << QString();

  if (!writeText(root.filePath(QStringLiteral("Allrun")), allrun, true, error) ||
      !writeText(root.filePath(QStringLiteral("Allclean")), clean.join(QLatin1Char('\n')), true, error) ||
      !writeText(root.filePath(QStringLiteral("README.txt")), readme.join(QLatin1Char('\n')), false, error))
    return false;
  if (written)
    *written = root.path();
  return true;
}

} // namespace ProjectExport
