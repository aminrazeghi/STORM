#include "cfdengine/WriteSettings.h"
#include "ProjectManager.h"
#include "ConfigManager.h"
#include "ExampleProjects.h"
#include "Logger.h"
#include "TerminalLauncher.h"
#include "cfdengine/history/History.h"
#include "cfdengine/history/Operations.h"
#include "cfdengine/history/Snapshot.h"
#include "cfdengine/solvers/ForkAdapter.h"

#include <QDir>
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

bool ProjectManager::newProjectFromExample(const QString &parentDir, const QString &id) {
    const QString folder = ExampleProjects::folder(id, m_examplesRoot);
    if (folder.isEmpty()) {
        emit errorOccurred(tr("There is no example %1.").arg(id));
        return false;
    }
    if (!QDir().mkpath(parentDir)) {
        emit errorOccurred(tr("Cannot create the folder %1").arg(parentDir));
        return false;
    }
    if (!createProject(parentDir, ExampleProjects::freeName(parentDir, id), {}, 1, 1, {}, folder))
        return false;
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
    m_case.snappy.processors = qMax(1, meshProcessors);
    if (solverProcessors > 1)
        m_case.setup.values.set(QStringLiteral("case/run/processors"), solverProcessors);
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

    const QString path = QDir(projectDir).filePath(projectName + QStringLiteral(".foam"));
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

    emit projectNameChanged();
    emit filePathChanged();
    emit solverChanged();
    emit isModifiedChanged();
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
		projectFilePath = "/tmp/testProject/testProject.foam";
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

    m_filePath = projectFilePath;
    m_modified = false;
    m_pendingGeometry.clear();

    emit projectNameChanged();
    emit filePathChanged();
    emit solverChanged();
    emit isModifiedChanged();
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
    emit projectSaved();
    Logger::info(QStringLiteral("Project saved: ") + m_filePath);
    return true;
}

bool ProjectManager::saveProjectAs(const QString &filePath) {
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
    markModified();
}

void ProjectManager::setBlockMesh(const BlockMeshSettings &settings) {
    m_case.blockMesh = settings;
    markModified();
}

void ProjectManager::setImportedMesh(const ImportedMesh &mesh) {
    m_case.importedMesh = mesh;
    markModified();
}

void ProjectManager::setSnappy(const SnappySettings &settings) {
    m_case.snappy = settings;
    markModified();
}

void ProjectManager::setCfMesh(const CfMeshSettings &settings) {
    m_case.cfMesh = settings;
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
    markModified();
    const bool saved = saveProject();
    emit geometryChanged();
    return saved;
}

void ProjectManager::removeGeometry(const QString &id) {
    const auto matches = [&](const QString &file) { return QFileInfo(file).completeBaseName() == id; };
    m_pendingGeometry.removeIf(matches);
    m_case.stlPatches.remove(id);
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

bool ProjectManager::storeGeometry(const QString &sourcePath) {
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
        const bool saved = saveProject();
        emit geometryChanged();
        return saved;
    }
    // Another extension may have the same name, and so the same viewport id
    const QString id = source.completeBaseName();
    m_case.geometry.removeIf([&](const QString &file) { return QFileInfo(file).completeBaseName() == id; });
    m_case.geometry.append(relative);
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
}
