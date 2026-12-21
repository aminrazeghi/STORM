#include "cfdengine/WriteSettings.h"
#include "ProjectManager.h"
#include "ConfigManager.h"
#include "ExampleProjects.h"
#include "Logger.h"
#include "TerminalLauncher.h"
#include "cfdengine/CadOrientation.h"
#include "cfdengine/MeshParameters.h"
#include "cfdengine/history/History.h"
#include "cfdengine/history/Operations.h"
#include "cfdengine/history/Snapshot.h"
#include "cfdengine/solvers/ForkAdapter.h"

#include <QCryptographicHash>
#include <QDir>
#include <QThread>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>

static const QString kCaseDirectoryName = QStringLiteral("case");
static const QString kGeometryDirectoryName = QStringLiteral("geometry");
static const QString kVersion = QStringLiteral("1.2");

ProjectManager::ProjectManager(QObject *parent) : QObject(parent) {
    // Every reported error also shows up in the Console widget
    connect(this, &ProjectManager::errorOccurred, this,
            [](const QString &message) { Logger::error(message); });
    // A CAD item's meshing, the STLs listed, or another project change what is suppressed
    connect(this, &ProjectManager::cadChanged, this, &ProjectManager::suppressionChanged);
    connect(this, &ProjectManager::geometryChanged, this, &ProjectManager::suppressionChanged);
    connect(this, &ProjectManager::filePathChanged, this, &ProjectManager::suppressionChanged);
}

bool ProjectManager::isProjectFileName(const QString &path) {
    const QString suffix = QFileInfo(path).suffix();
    return suffix.compare(QLatin1String(kProjectSuffix), Qt::CaseInsensitive) == 0 ||
           suffix.compare(QLatin1String(kLegacyProjectSuffix), Qt::CaseInsensitive) == 0;
}

ProjectManager &ProjectManager::instance() {
    static ProjectManager inst;
    return inst;
}

QString ProjectManager::caseDirectory() const {
    if (m_filePath.isEmpty() || m_case.caseDirectory.isEmpty())
        return {};
    return QDir::cleanPath(QFileInfo(m_filePath).absoluteDir().filePath(m_case.caseDirectory));
}

QString ProjectManager::previewImagePath() const {
    return m_filePath.isEmpty() ? QString() : QFileInfo(m_filePath).absoluteDir().filePath(QLatin1String(kProjectPreviewFile));
}

QString ProjectManager::projectDirectory() const {
    return m_filePath.isEmpty() ? QString() : QFileInfo(m_filePath).absolutePath();
}

bool ProjectManager::hasCase() const {
    const QString dir = caseDirectory();
    return !dir.isEmpty() && QFileInfo(dir).isDir();
}

QString ProjectManager::newProjectProblem(const QString &parentDir, const QString &name) {
    const QString projectName = name.trimmed();
    if (projectName.isEmpty())
        return QStringLiteral("Project name cannot be empty.");
    // Used as a directory and file name, and OpenFOAM tools dislike unusual ones
    static const QRegularExpression validName(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.-]*$"));
    if (!validName.match(projectName).hasMatch())
        return QStringLiteral("Project names can only contain letters, digits, '_', '-', and '.', "
                              "and must start with a letter or digit.");
    const QDir parent(parentDir);
    if (parentDir.isEmpty() || !parent.exists())
        return QStringLiteral("Directory does not exist: ") + parentDir;
    const QString projectDir = parent.filePath(projectName);
    if (QFileInfo::exists(projectDir))
        return QStringLiteral("Already exists, choose another name or location: ") + projectDir;
    const QString absoluteDir = QFileInfo(projectDir).absoluteFilePath();
    if (const QString problem = foamPathProblem(absoluteDir); !problem.isEmpty())
        return QStringLiteral("OpenFOAM cannot use this location: %1 %2. Choose a folder without them.")
            .arg(absoluteDir, problem);
    return {};
}

bool ProjectManager::newProject(const QString &parentDir,
                                const QString &name,
                                const QString &solver,
                                int meshProcessors,
                                int solverProcessors,
                                const QVariantMap &writeSettings) {
    return createProject(parentDir, name, solver, meshProcessors, solverProcessors, writeSettings, {});
}

QVariantList ProjectManager::examples() const {
    return ExampleProjects::list(m_examplesRoot);
}

int ProjectManager::processorCount() const {
    return qMax(1, QThread::idealThreadCount());
}

bool ProjectManager::newProjectFromExample(const QString &parentDir, const QString &id, int meshProcessors, int solverProcessors) {
    const QString folder = ExampleProjects::folder(id, m_examplesRoot);
    if (folder.isEmpty()) {
        emit errorOccurred(tr("There is no example %1.").arg(id));
        return false;
    }
    if (!QDir().mkpath(parentDir)) {
        emit errorOccurred(tr("Cannot create the folder %1").arg(parentDir));
        return false;
    }
    if (!createProject(parentDir, ExampleProjects::freeName(parentDir, id), {}, meshProcessors, solverProcessors, {}, folder))
        return false;
    // Its mesh file is in the case, copied with it
    m_exampleMeshImport = ExampleProjects::meshImport(id, m_examplesRoot);
    if (!m_exampleMeshImport.isEmpty())
        m_exampleMeshImport.insert(QStringLiteral("file"),
                                   QDir(caseDirectory()).filePath(m_exampleMeshImport.value(QStringLiteral("file")).toString()));
    emit exampleCreated(ExampleProjects::meshMethod(id, m_examplesRoot));
    return true;
}

bool ProjectManager::createProject(const QString &parentDir,
                                   const QString &name,
                                   const QString &solver,
                                   int meshProcessors,
                                   int solverProcessors,
                                   const QVariantMap &writeSettings,
                                   const QString &exampleFolder) {
    const QString projectName = name.trimmed();
    if (const QString problem = newProjectProblem(parentDir, projectName); !problem.isEmpty()) {
        emit errorOccurred(problem);
        return false;
    }
    const QString projectDir = QDir(parentDir).filePath(projectName);

    Logger::info(QStringLiteral("Creating project '%1' (solver: %2) in %3")
                     .arg(projectName, solver.isEmpty() ? QStringLiteral("not chosen yet") : solver, projectDir));

    QString error;
    const QString caseDir = QDir(projectDir).filePath(kCaseDirectoryName);
    if (!createCaseSkeleton(caseDir, &error)) {
        emit errorOccurred(error);
        return false;
    }
    if (!exampleFolder.isEmpty()) {
        if (!ExampleProjects::copyCase(exampleFolder, caseDir, &error)
            || !ExampleProjects::copyGeometry(exampleFolder, projectDir, &error)) {
            emit errorOccurred(error);
            return false;
        }
        // The example's picture, until a save takes one of the view
        QFile picture(QDir(exampleFolder).filePath(QString::fromLatin1(kProjectPreviewFile)));
        QFile copy(QDir(projectDir).filePath(QString::fromLatin1(kProjectPreviewFile)));
        if (picture.open(QIODevice::ReadOnly) && copy.open(QIODevice::WriteOnly))
            copy.write(picture.readAll());
        Logger::info(QStringLiteral("Copied the example %1 into %2").arg(QFileInfo(exampleFolder).fileName(), caseDir));
    }

    // Keep the open project untouched if writing fails
    const QString   previousName = m_projectName;
    const CaseModel previousCase = m_case;
    const QDateTime previousCreated = m_createdAt;
    const QJsonObject previousDocument = m_document;

    m_projectName = projectName;
    m_case        = CaseModel{solver, kCaseDirectoryName, {}, {}, {}};
    WriteSettings::apply(m_case.setup.values, writeSettings);
    m_createdAt   = QDateTime::currentDateTimeUtc();
    m_document    = QJsonObject();
    // An example's solver, physics, and run settings, over the new project's
    if (const QJsonObject settings = exampleFolder.isEmpty() ? QJsonObject() : ExampleProjects::projectSettings(exampleFolder);
        !settings.isEmpty()) {
        QJsonObject document = toJson();
        for (auto it = settings.begin(); it != settings.end(); ++it)
            if (it.key() != QLatin1String("name") && it.key() != QLatin1String("caseDirectory"))
                document.insert(it.key(), it.value());
        m_case     = CaseModel::fromJson(document);
        m_document = document;
    }
    // The process counts chosen, over an example's; 0 keeps the example's (or 1)
    if (meshProcessors > 0)
        m_case.snappy.processors = meshProcessors;
    if (solverProcessors > 1)
        m_case.setup.values.set(QStringLiteral("case/run/processors"), solverProcessors);
    else if (solverProcessors == 1)
        m_case.setup.values.remove(QStringLiteral("case/run/processors"));

    const QString path = QDir(projectDir).filePath(projectName + QLatin1Char('.') + kProjectSuffix);
    if (!writeToFile(path)) {
        m_projectName = previousName;
        m_case        = previousCase;
        m_createdAt   = previousCreated;
        m_document    = previousDocument;
        return false;
    }

    m_filePath = path;
    m_modified = false;

    const QStringList pending = m_pendingGeometry;
    m_pendingGeometry.clear();
    for (const QString &source : pending)
        storeGeometry(source);
    const QStringList pendingCad = std::exchange(m_pendingCad, QStringList());
    for (const QString &source : pendingCad)
        storeCad(source);
    checkpoint();

    emit projectNameChanged();
    emit filePathChanged();
    emit solverChanged();
    emit isModifiedChanged();
    emit cadChanged();  // an example brings its CAD; the last project's goes
    emit projectOpened();
    Logger::info(QStringLiteral("Project created: ") + path);
    Logger::info(QStringLiteral("OpenFOAM case: ") + caseDir);
    return true;
}

QUrl ProjectManager::folderUrl(const QString &filePath) const {
  const QString file = filePath.isEmpty() ? m_filePath : filePath;
  if (file.isEmpty())
    return {};
  return QUrl::fromLocalFile(QFileInfo(file).absolutePath());
}

bool ProjectManager::openTerminal(const QString &filePath, const QString &openFoamPath) {
  const QString file = filePath.isEmpty() ? m_filePath : filePath;
  if (file.isEmpty())
    return false;
  const QString folder = QFileInfo(file).absolutePath();
  const QString terminal = TerminalLauncher::open(folder, openFoamPath);
  if (terminal.isEmpty()) {
    emit errorOccurred(tr("No terminal was found to open in %1. On Linux, set TERMINAL to the one you use.").arg(folder));
    return false;
  }
  const bool withFoam = !TerminalLauncher::foamBashrc(openFoamPath).isEmpty();
  Logger::info(withFoam ? tr("Opened %1 in %2, with OpenFOAM loaded").arg(terminal, folder) : tr("Opened %1 in %2").arg(terminal, folder));
  return true;
}

bool ProjectManager::deleteProject(const QString &filePath, bool permanently) {
  const QFileInfo file(filePath);
  const QDir folder = file.absoluteDir();
  if (!file.exists()) {
    emit errorOccurred(tr("%1 no longer exists.").arg(filePath));
    return false;
  }
  if (!m_filePath.isEmpty() && QFileInfo(m_filePath).absoluteDir() == folder) {
    emit errorOccurred(tr("%1 is open. Open another project first, then delete it.").arg(file.completeBaseName()));
    return false;
  }
  if (folder.dirName() != file.completeBaseName()) {
    emit errorOccurred(tr("%1 is not in a folder of its own name, so its folder may hold other things. Delete it from the file browser instead.")
                  .arg(filePath));
    return false;
  }
  if (permanently) {
    if (!QDir(folder.absolutePath()).removeRecursively()) {
      emit errorOccurred(tr("Could not delete all of %1.").arg(folder.absolutePath()));
      return false;
    }
    Logger::info(tr("Deleted the project %1").arg(folder.absolutePath()));
    return true;
  }
  if (!QFile::moveToTrash(folder.absolutePath())) {
    emit trashFailed(filePath);
    return false;
  }
  Logger::info(tr("Moved the project %1 to the Trash").arg(folder.absolutePath()));
  return true;
}

bool ProjectManager::openProject(const QString &filePath) {
	// for debugging: using a predefined dummy project:
	QString projectFilePath;
	if (filePath == "dummy") {
		projectFilePath = "/tmp/testProject/testProject.storm";
		QDir dir;
		if (dir.mkpath("/tmp/testProject/")) {
			writeToFile(projectFilePath);
		}
	} else {
		projectFilePath = filePath;
	}
    Logger::info(QStringLiteral("Opening project: ") + projectFilePath);
    QFile f(projectFilePath);
    if (!f.open(QIODevice::ReadOnly)) {
        emit errorOccurred(QStringLiteral("Cannot open file: ") + projectFilePath);
        return false;
    }
    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(f.readAll(), &err);
    f.close();

    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        emit errorOccurred(QStringLiteral("Invalid project file: ") + err.errorString());
        return false;
    }
    if (!fromJson(doc.object()))
        return false;

    // A project from before .storm: its file takes the new name, unless one is there already
    if (const QFileInfo info(projectFilePath); info.suffix().compare(QLatin1String(kLegacyProjectSuffix), Qt::CaseInsensitive) == 0) {
        const QString renamed = info.dir().filePath(info.completeBaseName() + QLatin1Char('.') + kProjectSuffix);
        if (!QFile::exists(renamed) && QFile::rename(projectFilePath, renamed)) {
            Logger::info(QStringLiteral("Project file renamed to %1, the extension STORM projects now have").arg(renamed));
            projectFilePath = renamed;
        }
    }

    m_filePath = projectFilePath;
    m_modified = false;
    m_pendingGeometry.clear();
    m_pendingCad.clear();
    checkpoint();

    emit projectNameChanged();
    emit filePathChanged();
    emit solverChanged();
    emit isModifiedChanged();
    emit cadChanged();
    emit projectOpened();
    Logger::info(QStringLiteral("Project '%1' opened (solver: %2)")
                     .arg(m_projectName, m_case.solver.isEmpty() ? QStringLiteral("not chosen yet") : m_case.solver));
    if (m_case.caseDirectory.isEmpty())
        Logger::warning(QStringLiteral("This project has no OpenFOAM case directory."));
    else if (!hasCase())
        Logger::warning(QStringLiteral("OpenFOAM case directory not found: ") + caseDirectory());
    for (const QString &file : m_case.geometry) {
        if (!QFile::exists(geometryPath(file)))
            Logger::warning(QStringLiteral("Geometry file not found: ") + geometryPath(file));
    }
    return true;
}

bool ProjectManager::saveProject() {
    if (m_filePath.isEmpty()) {
        emit errorOccurred(QStringLiteral("No file path set — use Save As."));
        return false;
    }
    if (!writeToFile(m_filePath))
        return false;

    m_modified = false;
    emit isModifiedChanged();
    setChangedSinceSave(comparableDocument() != m_checkpoint);
    emit projectSaved();
    Logger::info(QStringLiteral("Project saved: ") + m_filePath);
    return true;
}

bool ProjectManager::saveChanges() {
    if (!saveProject())
        return false;
    checkpoint();
    return true;
}

bool ProjectManager::discardChanges() {
    if (m_filePath.isEmpty())
        return false;
    if (!m_changedSinceSave && !m_modified)
        return true;
    // What describes the files on disk is the document's now
    QJsonObject restored = m_checkpoint;
    const QJsonObject now = toJson();
    for (const QString &key : diskStateKeys())
        if (now.contains(key))
            restored[key] = now.value(key);
    const QJsonValue pipeline = now.value(QStringLiteral("physics")).toObject().value(QStringLiteral("pipeline"));
    if (restored.contains(QStringLiteral("physics")) && !pipeline.isUndefined()) {
        QJsonObject physics = restored.value(QStringLiteral("physics")).toObject();
        physics[QStringLiteral("pipeline")] = pipeline;
        restored[QStringLiteral("physics")] = physics;
    }
    const QString previousName = m_projectName;
    const CaseModel previousCase = m_case;
    const QJsonObject previousDocument = m_document;
    if (!fromJson(restored))
        return false;
    if (!writeToFile(m_filePath)) {
        m_projectName = previousName;
        m_case = previousCase;
        m_document = previousDocument;
        return false;
    }
    Logger::info(QStringLiteral("Changes not saved: ") + m_filePath + QStringLiteral(" is as it was when last saved"));
    m_modified = false;
    emit isModifiedChanged();
    checkpoint();
    emit solverChanged();
    emit geometryChanged();
    emit cadChanged();
    emit expressionsChanged();
    return true;
}

QStringList ProjectManager::diskStateKeys() {
    return {QStringLiteral("generatedFiles"), QStringLiteral("meshMethod"), QStringLiteral("importedMesh")};
}

QJsonObject ProjectManager::comparableDocument() const {
    // Less the time of saving and what follows the files on disk (a case written, a mesh
    // made): those are not changes Don't Save could take back
    QJsonObject document = toJson();
    document.remove(QStringLiteral("modified"));
    for (const QString &key : diskStateKeys())
        document.remove(key);
    if (document.contains(QStringLiteral("physics"))) {
        QJsonObject physics = document.value(QStringLiteral("physics")).toObject();
        physics.remove(QStringLiteral("pipeline"));
        document[QStringLiteral("physics")] = physics;
    }
    return document;
}

void ProjectManager::checkpoint() {
    m_checkpoint = comparableDocument();
    setChangedSinceSave(false);
}

void ProjectManager::setChangedSinceSave(bool changed) {
    if (m_changedSinceSave == changed)
        return;
    m_changedSinceSave = changed;
    emit hasChangesSinceSaveChanged();
}

bool ProjectManager::saveProjectAs(const QString &givenPath) {
    // Always a .storm file
    QString filePath = givenPath;
    if (QFileInfo(filePath).suffix().compare(QLatin1String(kProjectSuffix), Qt::CaseInsensitive) != 0)
        filePath += QLatin1Char('.') + QLatin1String(kProjectSuffix);
    // The case stays where it is, so its relative path may change
    const QString previousCaseDirectory = m_case.caseDirectory;
    const QStringList previousGeometry = m_case.geometry;
    const QDir newDirectory = QFileInfo(filePath).absoluteDir();
    if (const QString dir = caseDirectory(); !dir.isEmpty())
        m_case.caseDirectory = newDirectory.relativeFilePath(dir);
    if (!m_filePath.isEmpty()) {
        for (QString &file : m_case.geometry)
            file = newDirectory.relativeFilePath(geometryPath(file));
    }

    if (!writeToFile(filePath)) {
        m_case.caseDirectory = previousCaseDirectory;
        m_case.geometry = previousGeometry;
        return false;
    }

    const bool pathChanged = (m_filePath != filePath);
    m_filePath = filePath;
    m_modified = false;

    if (pathChanged)
        emit filePathChanged();
    emit isModifiedChanged();
    checkpoint();
    emit projectSaved();
    Logger::info(QStringLiteral("Project saved as: ") + filePath);
    return true;
}

void ProjectManager::setSolver(const QString &solver) {
    if (m_case.solver == solver)
        return;
    m_case.solver = solver;
    emit solverChanged();
    markModified();
}

void ProjectManager::setSetup(const CaseSetup &setup) {
    if (setup.tree.regions.isEmpty() || m_case.setup == setup)
        return;
    m_case.setup = setup;
    const bool followed = MeshParameters::resolve(m_case);
    markModified();
    if (followed)
        emit meshSettingsFollowed();
}

void ProjectManager::setMeshNumber(const QString &key, double value) {
    const CaseModel before = m_case;
    MeshParameters::setNumber(m_case, key, value);
    followMeshSettings(before);
    markModified();
    emit meshSettingsFollowed();
}

void ProjectManager::followMeshSettings(const CaseModel &before) {
    if (MeshParameters::follow(m_case, before))
        emit expressionsChanged();
}

void ProjectManager::setBlockMesh(const BlockMeshSettings &settings) {
    const CaseModel before = m_case;
    m_case.blockMesh = settings;
    followMeshSettings(before);
    markModified();
}

void ProjectManager::setImportedMesh(const ImportedMesh &mesh) {
    m_case.importedMesh = mesh;
    markModified();
}

void ProjectManager::setSnappy(const SnappySettings &settings) {
    const CaseModel before = m_case;
    m_case.snappy = settings;
    followMeshSettings(before);
    markModified();
}

void ProjectManager::setCfMesh(const CfMeshSettings &settings) {
    const CaseModel before = m_case;
    m_case.cfMesh = settings;
    followMeshSettings(before);
    markModified();
}

void ProjectManager::setMeshMethod(const QString &method) {
    m_case.meshMethod = method;
    markModified();
}

void ProjectManager::setMeshingMethod(MeshingMethod method) {
    m_case.meshingMethod = method;
    markModified();
}

void ProjectManager::setRenumberMesh(bool renumber) {
    m_case.renumberMesh = renumber;
    markModified();
}

void ProjectManager::recordGeneratedFile(const QString &relativePath, const QString &hash) {
    // No hash: the file is no longer STORM's, such as a blockMeshDict imported
    if (hash.isEmpty())
        m_case.generatedFiles.remove(relativePath);
    else
        m_case.generatedFiles[relativePath] = hash;
    markModified();
}

void ProjectManager::setStlPatches(const QString &id, const QVector<StlPatch> &patches) {
    if (patches.isEmpty())
        m_case.stlPatches.remove(id);
    else
        m_case.stlPatches[id] = patches;
    markModified();
}

bool ProjectManager::addGeometry(const QString &sourcePath) {
    if (m_filePath.isEmpty()) {
        const QString id = QFileInfo(sourcePath).completeBaseName();
        m_pendingGeometry.removeIf([&](const QString &source) {
            return QFileInfo(source).completeBaseName() == id;
        });
        m_pendingGeometry.append(sourcePath);
        return true;
    }
    return storeGeometry(sourcePath);
}

bool ProjectManager::importGeometry(const QString &sourcePath) {
    if (!m_history || m_filePath.isEmpty())
        return addGeometry(sourcePath);
    const QFileInfo source(sourcePath);
    auto operation = std::make_unique<ImportStlOperation>(
        QJsonObject{{QStringLiteral("id"), source.completeBaseName()},
                    {QStringLiteral("file"), kGeometryDirectoryName + QLatin1Char('/') + source.fileName()}});
    return m_history->run(std::move(operation), [&] { return addGeometry(sourcePath); });
}

bool ProjectManager::restoreDocument(const QStringList &paths, const QJsonObject &entries) {
    if (m_filePath.isEmpty())
        return false;
    QJsonObject document = toJson();
    for (const QString &path : paths)
        Snapshot::setValueAt(document, path, entries.contains(path) ? entries.value(path) : QJsonValue(QJsonValue::Undefined));
    m_case = CaseModel::fromJson(document);
    m_document = document;
    MeshParameters::reconcile(m_case);
    markModified();
    const bool saved = saveProject();
    emit expressionsChanged();
    emit geometryChanged();
    emit cadChanged();
    return saved;
}

void ProjectManager::removeGeometry(const QString &id) {
    const auto matches = [&](const QString &file) { return QFileInfo(file).completeBaseName() == id; };
    m_pendingGeometry.removeIf(matches);
    m_case.stlPatches.remove(id);
    m_case.suppressed.removeAll(id);
    if (m_case.geometry.removeIf(matches) > 0 && !m_filePath.isEmpty())
        saveProject();
    emit geometryChanged();
}

bool ProjectManager::renameGeometry(const QString &id, const QString &newId) {
    const QString name = newId.trimmed();
    if (name.isEmpty() || name.startsWith(QLatin1Char('.')) || name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\'))) {
        emit errorOccurred(QStringLiteral("\"%1\" cannot name a file.").arg(name));
        return false;
    }
    for (QString &file : m_case.geometry) {
        const QFileInfo info(geometryPath(file));
        if (info.completeBaseName() != id)
            continue;
        const QString target = name + QLatin1Char('.') + info.suffix();
        for (const QString &other : m_case.geometry) {
            if (QFileInfo(other).completeBaseName() == name) {
                emit errorOccurred(QStringLiteral("The project already has an STL named %1.").arg(name));
                return false;
            }
        }
        if (!info.dir().rename(info.fileName(), target)) {
            emit errorOccurred(QStringLiteral("Cannot rename %1 to %2. A file of that name may be there already.").arg(info.fileName(), target));
            return false;
        }
        file = QFileInfo(file).dir().filePath(target);
        if (m_case.stlPatches.contains(id))
            m_case.stlPatches[name] = m_case.stlPatches.take(id);
        if (m_case.suppressed.removeAll(id) > 0)
            m_case.suppressed.append(name);
        const bool saved = saveProject();
        emit geometryChanged();
        return saved;
    }
    emit errorOccurred(QStringLiteral("The project has no STL named %1.").arg(id));
    return false;
}

QStringList ProjectManager::geometryFiles() const {
    QStringList files;
    if (m_filePath.isEmpty())
        return files;
    for (const QString &file : m_case.geometry) {
        if (const QString path = geometryPath(file); QFile::exists(path))
            files.append(path);
    }
    return files;
}

QStringList ProjectManager::meshedGeometryFiles() const {
    QStringList files = geometryFiles();
    files.removeIf([this](const QString &file) { return isSuppressed(QFileInfo(file).completeBaseName()); });
    return files;
}

QStringList ProjectManager::suppressed() const {
    QStringList ids;
    if (m_filePath.isEmpty())
        return ids;
    for (const CadItem &item : m_case.cad) {
        if (!item.meshed)
            ids.append(item.id);
    }
    for (const QString &id : m_case.suppressed) {
        if (!ids.contains(id))
            ids.append(id);
    }
    return ids;
}

bool ProjectManager::isSuppressed(const QString &id) const {
    if (const CadItem *item = cadItem(id); item && !item->meshed)
        return true;
    return m_case.suppressed.contains(id);
}

void ProjectManager::setSuppressed(const QString &id, bool suppressed) {
    // A CAD item and the STL it became are one
    if (cadItem(id)) {
        m_case.suppressed.removeAll(id);
        setCadMeshed(id, !suppressed);
        return;
    }
    if (suppressed == m_case.suppressed.contains(id))
        return;
    if (suppressed)
        m_case.suppressed.append(id);
    else
        m_case.suppressed.removeAll(id);
    if (!m_filePath.isEmpty())
        saveProject();
    emit suppressionChanged();
}

// ── CAD ──

QVariantList ProjectManager::cadItems() const {
    QVariantList items;
    if (m_filePath.isEmpty())
        return items;
    const QStringList pending = cadPendingConversion();
    for (const CadItem &item : m_case.cad) {
        QStringList ports;
        for (const QString &port : item.ports)
            ports << QFileInfo(port).completeBaseName();
        items.append(QVariantMap{{QStringLiteral("id"), item.id},
                                 {QStringLiteral("kind"), item.kind},
                                 {QStringLiteral("source"), item.source},
                                 {QStringLiteral("meshed"), item.meshed},
                                 {QStringLiteral("converted"), item.meshed && !pending.contains(item.id)},
                                 // The STL it became, as recorded when converted, by its id
                                 {QStringLiteral("stl"), item.stl.isEmpty() ? QString() : QFileInfo(item.stl).completeBaseName()},
                                 {QStringLiteral("file"), geometryPath(item.file)},
                                 {QStringLiteral("exists"), QFile::exists(geometryPath(item.file))},
                                 {QStringLiteral("ports"), ports},
                                 // The program it came from, and which axis of the file imported is up now
                                 {QStringLiteral("madeIn"), item.madeIn},
                                 {QStringLiteral("upBefore"), CadOrientation::upBefore(item.turn)},
                                 {QStringLiteral("turned"), !CadOrientation::isIdentity(item.turn)}});
    }
    return items;
}

const CadItem *ProjectManager::cadItem(const QString &id) const {
    for (const CadItem &item : m_case.cad) {
        if (item.id == id)
            return &item;
    }
    return nullptr;
}

CadItem *ProjectManager::findCad(const QString &id) {
    for (CadItem &item : m_case.cad) {
        if (item.id == id)
            return &item;
    }
    return nullptr;
}

bool ProjectManager::importCad(const QString &file) {
    // A URL from a file dialog: spaces and the like are percent-encoded
    const QString sourcePath = file.startsWith(QLatin1String("file:")) ? QUrl(file).toLocalFile() : file;
    const QFileInfo source(sourcePath);
    if (m_filePath.isEmpty()) {
        m_pendingCad.removeIf([&](const QString &file) { return QFileInfo(file).completeBaseName() == source.completeBaseName(); });
        m_pendingCad.append(sourcePath);
        return true;
    }
    if (!m_history)
        return storeCad(sourcePath);
    auto operation = std::make_unique<ImportCadOperation>(
        QJsonObject{{QStringLiteral("id"), source.completeBaseName()},
                    {QStringLiteral("file"), kGeometryDirectoryName + QLatin1Char('/') + source.fileName()}});
    return m_history->run(std::move(operation), [&] { return storeCad(sourcePath); });
}

bool ProjectManager::storeCad(const QString &sourcePath) {
    const QFileInfo source(sourcePath);
    const QDir projectDir = QFileInfo(m_filePath).absoluteDir();
    const QString relative = kGeometryDirectoryName + QLatin1Char('/') + source.fileName();
    const QString destination = projectDir.filePath(relative);
    if (source.canonicalFilePath() != QFileInfo(destination).canonicalFilePath()) {
        const QString partial = destination + QStringLiteral(".part");
        QFile::remove(partial);
        if (!projectDir.mkpath(kGeometryDirectoryName) || !QFile::copy(sourcePath, partial) ||
            (QFile::exists(destination) && !QFile::remove(destination)) || !QFile::rename(partial, destination)) {
            QFile::remove(partial);
            emit errorOccurred(QStringLiteral("Cannot copy %1 to the project: %2").arg(sourcePath, destination));
            return false;
        }
        QFile(destination).setPermissions(QFile(destination).permissions() | QFileDevice::WriteOwner);
        Logger::info(QStringLiteral("Stored CAD in project: ") + destination);
    }
    const QString id = source.completeBaseName();
    CadItem item;
    item.id = id;
    item.file = relative;
    item.madeIn = CadOrientation::detect(destination).software;
    // A part imported again keeps whether its fluid stands in for it
    if (const CadItem *previous = cadItem(id); previous && !previous->isFluid())
        item.meshed = previous->meshed;
    m_case.cad.removeIf([&](const CadItem &other) { return other.id == id; });
    m_case.cad.append(item);
    const bool saved = saveProject();
    emit cadChanged();
    emit cadImported(id);
    return saved;
}

void ProjectManager::removeCad(const QString &id) {
    m_pendingCad.removeIf([&](const QString &file) { return QFileInfo(file).completeBaseName() == id; });
    const CadItem *item = cadItem(id);
    if (!item)
        return;
    const QString source = item->isFluid() ? item->source : QString();
    m_case.cad.removeIf([&](const CadItem &other) { return other.id == id; });
    if (CadItem *part = findCad(source))
        part->meshed = true;
    if (!m_filePath.isEmpty())
        saveProject();
    emit cadChanged();
}

void ProjectManager::setCadMeshed(const QString &id, bool meshed) {
    CadItem *item = findCad(id);
    if (!item || item->meshed == meshed)
        return;
    item->meshed = meshed;
    saveProject();
    emit cadChanged();
}

QString ProjectManager::cadHash(const CadItem &item) const {
    QStringList files{item.file};
    files += item.ports;
    // Kept while its files' sizes and times are the same: QML asks for the CAD items, and so
    // for these hashes, on every change, and 42 parts' files hashed each time froze the window
    QString key;
    for (const QString &relative : files) {
        const QFileInfo info(geometryPath(relative));
        key += QStringLiteral("%1|%2|%3;").arg(info.absoluteFilePath()).arg(info.exists() ? info.size() : -1)
                   .arg(info.exists() ? info.lastModified().toMSecsSinceEpoch() : 0);
    }
    const auto cached = m_cadHashes.constFind(key);
    if (cached != m_cadHashes.cend())
        return *cached;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (const QString &relative : files) {
        QFile file(geometryPath(relative));
        hash.addData(relative.toUtf8());
        if (file.open(QIODevice::ReadOnly))
            hash.addData(&file);
    }
    const QString result = QString::fromLatin1(hash.result().toHex());
    m_cadHashes.insert(key, result);
    return result;
}

QStringList ProjectManager::cadPendingConversion() const {
    QStringList pending;
    if (m_filePath.isEmpty())
        return pending;
    for (const CadItem &item : m_case.cad) {
        if (!item.meshed || !QFile::exists(geometryPath(item.file)))
            continue;
        if (item.stl.isEmpty() || !m_case.geometry.contains(item.stl) || !QFile::exists(geometryPath(item.stl)) ||
            item.convertedHash != cadHash(item))
            pending << item.id;
    }
    return pending;
}

// Copies a CAD item's STEP file and ports (<id>.step and ports/<port>.step in directory)
// into geometry/ and lists it as it is, meshed, replacing one of the same id; not saved
bool ProjectManager::storeCadFiles(const CadItem &given, const QString &directory, QString *error) {
    const QDir projectDir = QFileInfo(m_filePath).absoluteDir();
    const QDir from(directory);
    const QString portsRelative = kGeometryDirectoryName + QLatin1Char('/') + given.id + QStringLiteral("_ports");
    const QString step = kGeometryDirectoryName + QLatin1Char('/') + given.id + QStringLiteral(".step");
    if (!projectDir.mkpath(kGeometryDirectoryName)) {
        *error = QStringLiteral("Cannot create %1").arg(projectDir.filePath(kGeometryDirectoryName));
        return false;
    }
    QFile::remove(projectDir.filePath(step));
    if (!QFile::copy(from.filePath(given.id + QStringLiteral(".step")), projectDir.filePath(step))) {
        *error = QStringLiteral("Cannot copy %1 to %2").arg(given.id, projectDir.filePath(step));
        return false;
    }
    QDir(projectDir.filePath(portsRelative)).removeRecursively();
    CadItem item = given;
    item.file = step;
    item.meshed = true;
    item.stl.clear();
    item.convertedHash.clear();
    item.ports.clear();
    if (!given.ports.isEmpty() && !projectDir.mkpath(portsRelative)) {
        *error = QStringLiteral("Cannot create %1").arg(projectDir.filePath(portsRelative));
        return false;
    }
    for (const QString &port : given.ports) {
        const QString relative = portsRelative + QLatin1Char('/') + port + QStringLiteral(".step");
        if (!QFile::copy(from.filePath(QStringLiteral("ports/") + port + QStringLiteral(".step")), projectDir.filePath(relative))) {
            *error = QStringLiteral("Cannot copy the port %1 to the project").arg(port);
            return false;
        }
        item.ports << relative;
    }
    // Its STL, from an earlier extraction, stays listed until it is converted again
    if (const CadItem *previous = cadItem(given.id)) {
        item.stl = previous->stl;
        item.convertedHash = previous->convertedHash;
    }
    m_case.cad.removeIf([&](const CadItem &other) { return other.id == given.id; });
    m_case.cad.append(item);
    return true;
}

QString ProjectManager::uniqueGeometryId(const QString &wanted) const {
    const auto taken = [&](const QString &id) {
        if (cadItem(id))
            return true;
        for (const QString &file : m_case.geometry) {
            if (QFileInfo(file).completeBaseName() == id)
                return true;
        }
        return QFile::exists(geometryPath(kGeometryDirectoryName + QLatin1Char('/') + id + QStringLiteral(".stl"))) ||
               QFile::exists(geometryPath(kGeometryDirectoryName + QLatin1Char('/') + id + QStringLiteral(".step")));
    };
    QString id = wanted;
    for (int n = 2; taken(id); ++n)
        id = QStringLiteral("%1_%2").arg(wanted).arg(n);
    return id;
}

bool ProjectManager::addSplitStl(const QString &sourceId, const QString &stlPath, const QVector<StlPatch> &patches) {
    if (m_filePath.isEmpty() || !storeGeometry(stlPath))
        return false;
    setStlPatches(QFileInfo(stlPath).completeBaseName(), patches);
    // The whole stands aside for its part
    setSuppressed(sourceId, true);
    const bool saved = saveProject();
    emit geometryChanged();
    return saved;
}

bool ProjectManager::runOperation(std::unique_ptr<Operation> operation, const std::function<bool()> &action) {
    if (!m_history)
        return action();
    return m_history->run(std::move(operation), action);
}

bool ProjectManager::addSplitCad(const QString &sourceId, const CadItem &item, const QString &directory, QString *error) {
    if (m_filePath.isEmpty()) {
        *error = QStringLiteral("Create or open a project first.");
        return false;
    }
    if (!storeCadFiles(item, directory, error))
        return false;
    m_case.suppressed.removeAll(sourceId);
    if (CadItem *source = findCad(sourceId))
        source->meshed = false;
    const bool saved = saveProject();
    emit cadChanged();
    return saved;
}

bool ProjectManager::addSplitCads(const QString &sourceId, const QVector<CadItem> &items, const QString &directory, QString *error) {
    if (m_filePath.isEmpty()) {
        *error = QStringLiteral("Create or open a project first.");
        return false;
    }
    for (const CadItem &item : items) {
        if (!storeCadFiles(item, directory, error))
            return false;
    }
    m_case.suppressed.removeAll(sourceId);
    if (CadItem *source = findCad(sourceId))
        source->meshed = false;
    const bool saved = saveProject();
    emit cadChanged();
    return saved;
}

bool ProjectManager::replaceCadFile(const QString &id, const QString &file, QString *error) {
    const CadItem *item = cadItem(id);
    if (!item) {
        *error = QStringLiteral("The project has no CAD item named %1.").arg(id);
        return false;
    }
    const QString target = projectPath(item->file);
    QFile::remove(target);
    if (!QFile::copy(file, target)) {
        *error = QStringLiteral("Cannot write %1.").arg(target);
        return false;
    }
    emit cadChanged();
    return true;
}

bool ProjectManager::turnCadFile(const QString &id, const QString &file, const std::array<double, 9> &rotation, QString *error) {
    if (!replaceCadFile(id, file, error))
        return false;
    CadItem *item = findCad(id);
    item->turn = CadOrientation::compose(rotation, item->turn);
    saveProject();
    emit cadChanged();
    return true;
}

bool ProjectManager::addFluidDomain(const CadItem &fluid, const QString &directory, QString *error) {
    if (m_filePath.isEmpty()) {
        *error = QStringLiteral("Create or open a project first.");
        return false;
    }
    if (!cadItem(fluid.source)) {
        *error = QStringLiteral("The project has no part named %1.").arg(fluid.source);
        return false;
    }
    if (const CadItem *other = cadItem(fluid.id); other && !other->isFluid()) {
        *error = QStringLiteral("%1 names a part of the project: give the fluid another name.").arg(fluid.id);
        return false;
    }
    const auto store = [&]() {
        CadItem item = fluid;
        item.kind = QStringLiteral("fluid");
        if (!storeCadFiles(item, directory, error))
            return false;
        if (CadItem *part = findCad(fluid.source))
            part->meshed = false;
        const bool saved = saveProject();
        emit cadChanged();
        return saved;
    };
    if (!m_history)
        return store();
    auto operation = std::make_unique<FluidDomainOperation>(
        QJsonObject{{QStringLiteral("id"), fluid.source}, {QStringLiteral("name"), fluid.id}});
    return m_history->run(std::move(operation), store);
}

bool ProjectManager::adoptCadStl(const QString &id, const QString &stlPath, const QVector<StlPatch> &patches) {
    return adoptCadStls({CadStl{id, stlPath, patches}}).size() == 1;
}

QStringList ProjectManager::adoptCadStls(const QVector<CadStl> &stls) {
    QStringList adopted;
    for (const CadStl &stl : stls) {
        if (!cadItem(stl.id) || !storeGeometry(stl.stlPath, false))
            continue;
        CadItem *item = findCad(stl.id);
        item->stl = kGeometryDirectoryName + QLatin1Char('/') + QFileInfo(stl.stlPath).fileName();
        item->convertedHash = cadHash(*item);
        // Patches of the parts storeGeometry has just written
        setStlPatches(QFileInfo(stl.stlPath).completeBaseName(), stl.patches);
        adopted << stl.id;
    }
    if (adopted.isEmpty())
        return adopted;
    if (!saveProject())
        adopted.clear();
    emit geometryChanged();
    emit cadChanged();
    return adopted;
}

bool ProjectManager::isDebugBuild() const {
#ifdef QT_DEBUG
		return true;
#else
		return false;
#endif // QT_DEBUG
}

// --- private ---

QString ProjectManager::geometryPath(const QString &relativePath) const {
    return QDir::cleanPath(QFileInfo(m_filePath).absoluteDir().filePath(relativePath));
}

bool ProjectManager::storeGeometry(const QString &sourcePath, bool commit) {
    const QFileInfo source(sourcePath);
    const QDir projectDir = QFileInfo(m_filePath).absoluteDir();
    const QString relative = kGeometryDirectoryName + QLatin1Char('/') + source.fileName();
    const QString destination = projectDir.filePath(relative);

    if (source.canonicalFilePath() != QFileInfo(destination).canonicalFilePath()) {
        // Through a temporary file: a failed copy cannot damage the stored one
        const QString partial = destination + QStringLiteral(".part");
        QFile::remove(partial);
        if (!projectDir.mkpath(kGeometryDirectoryName) || !QFile::copy(sourcePath, partial) ||
            (QFile::exists(destination) && !QFile::remove(destination)) ||
            !QFile::rename(partial, destination)) {
            QFile::remove(partial);
            emit errorOccurred(QStringLiteral("Cannot copy %1 to the project: %2").arg(sourcePath, destination));
            return false;
        }
        Logger::info(QStringLiteral("Stored STL in project: ") + destination);
        // They were made of the replaced file's parts
        m_case.stlPatches.remove(source.completeBaseName());
    }

    if (m_case.geometry.contains(relative)) {
        if (!commit)
            return true;
        const bool saved = saveProject();
        emit geometryChanged();
        return saved;
    }
    // Another extension may have the same name, and so the same viewport id
    const QString id = source.completeBaseName();
    m_case.geometry.removeIf([&](const QString &file) { return QFileInfo(file).completeBaseName() == id; });
    m_case.geometry.append(relative);
    if (!commit)
        return true;
    // The copy is on disk already, so the reference must be too
    const bool saved = saveProject();
    emit geometryChanged();
    return saved;
}

QJsonObject ProjectManager::toJson() const {
    QJsonObject obj = m_document;
    obj[QStringLiteral("version")]  = kVersion;
    obj[QStringLiteral("name")]     = m_projectName;
    obj[QStringLiteral("created")]  = m_createdAt.toString(Qt::ISODate);
    obj[QStringLiteral("modified")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    m_case.writeTo(obj);
    return obj;
}

bool ProjectManager::fromJson(const QJsonObject &obj) {
    if (!obj.contains(QStringLiteral("name")) ||
        !obj.contains(QStringLiteral("solver"))) {
        emit errorOccurred(QStringLiteral("Malformed project file: missing required fields."));
        return false;
    }
    m_projectName = obj[QStringLiteral("name")].toString();
    m_case        = CaseModel::fromJson(obj);
    m_document    = obj;
    m_createdAt   = QDateTime::fromString(
        obj[QStringLiteral("created")].toString(), Qt::ISODate);
    return true;
}

bool ProjectManager::writeToFile(const QString &path) {
    // QSaveFile: a failed write cannot damage an existing project file
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        emit errorOccurred(QStringLiteral("Cannot write file: ") + path);
        return false;
    }
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        emit errorOccurred(QStringLiteral("Cannot write file: ") + path);
        return false;
    }
    return true;
}

void ProjectManager::markModified() {
    if (!m_modified) {
        m_modified = true;
        emit isModifiedChanged();
    }
    setChangedSinceSave(true);
}
