#include "ProjectManager.h"
#include "Logger.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>

static const QString kCaseDirectoryName = QStringLiteral("case");
static const QString kVersion = QStringLiteral("1.1");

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

bool ProjectManager::hasCase() const {
    const QString dir = caseDirectory();
    return !dir.isEmpty() && QFileInfo(dir).isDir();
}

bool ProjectManager::newProject(const QString &parentDir,
                                const QString &name,
                                const QString &solver) {
    const QString projectName = name.trimmed();
    if (projectName.isEmpty()) {
        emit errorOccurred(QStringLiteral("Project name cannot be empty."));
        return false;
    }
    // Used as a directory and file name, and OpenFOAM tools dislike unusual ones
    static const QRegularExpression validName(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.-]*$"));
    if (!validName.match(projectName).hasMatch()) {
        emit errorOccurred(QStringLiteral("Project names can only contain letters, digits, '_', '-', and '.', "
                                          "and must start with a letter or digit."));
        return false;
    }
    QDir parent(parentDir);
    if (parentDir.isEmpty() || !parent.exists()) {
        emit errorOccurred(QStringLiteral("Directory does not exist: ") + parentDir);
        return false;
    }

    const QString projectDir = parent.filePath(projectName);
    if (QFileInfo::exists(projectDir)) {
        emit errorOccurred(QStringLiteral("Already exists, choose another name or location: ") + projectDir);
        return false;
    }

    Logger::info(QStringLiteral("Creating project '%1' (solver: %2) in %3")
                     .arg(projectName, solver, projectDir));

    QString error;
    const QString caseDir = QDir(projectDir).filePath(kCaseDirectoryName);
    if (!createCaseSkeleton(caseDir, &error)) {
        emit errorOccurred(error);
        return false;
    }

    // Keep the open project untouched if writing fails
    const QString   previousName = m_projectName;
    const CaseModel previousCase = m_case;
    const QDateTime previousCreated = m_createdAt;
    const QJsonObject previousDocument = m_document;

    m_projectName = projectName;
    m_case        = CaseModel{solver, kCaseDirectoryName};
    m_createdAt   = QDateTime::currentDateTimeUtc();
    m_document    = QJsonObject();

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

    emit projectNameChanged();
    emit filePathChanged();
    emit solverChanged();
    emit isModifiedChanged();
    emit projectOpened();
    Logger::info(QStringLiteral("Project created: ") + path);
    Logger::info(QStringLiteral("OpenFOAM case: ") + caseDir);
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

    emit projectNameChanged();
    emit filePathChanged();
    emit solverChanged();
    emit isModifiedChanged();
    emit projectOpened();
    Logger::info(QStringLiteral("Project '%1' opened (solver: %2)")
                     .arg(m_projectName, m_case.solver));
    if (m_case.caseDirectory.isEmpty())
        Logger::warning(QStringLiteral("This project has no OpenFOAM case directory."));
    else if (!hasCase())
        Logger::warning(QStringLiteral("OpenFOAM case directory not found: ") + caseDirectory());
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
    if (const QString dir = caseDirectory(); !dir.isEmpty())
        m_case.caseDirectory = QFileInfo(filePath).absoluteDir().relativeFilePath(dir);

    if (!writeToFile(filePath)) {
        m_case.caseDirectory = previousCaseDirectory;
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

bool ProjectManager::isDebugBuild() const {
#ifdef QT_DEBUG
		return true;
#else
		return false;
#endif // QT_DEBUG
}

// --- private ---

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
