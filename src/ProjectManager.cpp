#include "ProjectManager.h"
#include "Logger.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <qevent.h>

static const QString kVersion = QStringLiteral("1.0");

ProjectManager::ProjectManager(QObject *parent) : QObject(parent) {
    // Every reported error also shows up in the Console widget
    connect(this, &ProjectManager::errorOccurred, this,
            [](const QString &message) { Logger::error(message); });
}

ProjectManager &ProjectManager::instance() {
    static ProjectManager inst;
    return inst;
}

bool ProjectManager::newProject(const QString &dirPath,
                                const QString &name,
                                const QString &solver) {
    if (name.trimmed().isEmpty()) {
        emit errorOccurred(QStringLiteral("Project name cannot be empty."));
        return false;
    }
    QDir dir(dirPath);
    if (!dir.exists()) {
        emit errorOccurred(QStringLiteral("Directory does not exist: ") + dirPath);
        return false;
    }

    const QString path = dir.filePath(name.trimmed() + QStringLiteral(".foam"));
    Logger::info(QStringLiteral("Creating project '%1' (solver: %2) in %3")
                     .arg(name.trimmed(), solver, dir.absolutePath()));

    m_projectName = name.trimmed();
    m_solver      = solver;
    m_createdAt   = QDateTime::currentDateTimeUtc();
    m_filePath    = path;
    m_modified    = false;

    if (!writeToFile(path)) {
        m_filePath.clear();
        return false;
    }

    emit projectNameChanged();
    emit filePathChanged();
    emit solverChanged();
    emit isModifiedChanged();
    emit projectOpened();
    Logger::info(QStringLiteral("Project created: ") + path);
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
                     .arg(m_projectName, m_solver));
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
    if (!writeToFile(filePath))
        return false;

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
    if (m_solver == solver)
        return;
    m_solver = solver;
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
    QJsonObject obj;
    obj[QStringLiteral("version")]  = kVersion;
    obj[QStringLiteral("name")]     = m_projectName;
    obj[QStringLiteral("solver")]   = m_solver;
    obj[QStringLiteral("created")]  = m_createdAt.toString(Qt::ISODate);
    obj[QStringLiteral("modified")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    return obj;
}

bool ProjectManager::fromJson(const QJsonObject &obj) {
    if (!obj.contains(QStringLiteral("name")) ||
        !obj.contains(QStringLiteral("solver"))) {
        emit errorOccurred(QStringLiteral("Malformed project file: missing required fields."));
        return false;
    }
    m_projectName = obj[QStringLiteral("name")].toString();
    m_solver      = obj[QStringLiteral("solver")].toString();
    m_createdAt   = QDateTime::fromString(
        obj[QStringLiteral("created")].toString(), Qt::ISODate);
    return true;
}

bool ProjectManager::writeToFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit errorOccurred(QStringLiteral("Cannot write file: ") + path);
        return false;
    }
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    return true;
}

void ProjectManager::markModified() {
    if (!m_modified) {
        m_modified = true;
        emit isModifiedChanged();
    }
}
