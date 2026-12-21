#include "ConfigManager.h"
#include "ProjectManager.h"
#include "cfdengine/FoamEnvironment.h"
#include "cfdengine/solvers/ForkAdapter.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonArray>
#include <algorithm>
#include <QDebug>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

namespace {

// STORM_SHIPPED_OPENFOAM (an installation directory) overrides where the
// packaging scripts put it: <app>/../openfoam, or <app>/OpenFOAM-v* on Windows
QString findShippedOpenFoam() {
#ifdef Q_OS_WIN
    const bool windows = true;
#else
    const bool windows = false;
#endif
    const QString relativeBashrc = QStringLiteral("etc/bashrc");
    const QString override = qEnvironmentVariable("STORM_SHIPPED_OPENFOAM");
    if (!override.isEmpty()) {
        if (windows)
            return QFileInfo(override).isDir() ? QDir(override).absolutePath() : QString();
        const QFileInfo bashrc(QDir(override).filePath(relativeBashrc));
        return bashrc.exists() ? bashrc.canonicalFilePath() : QString();
    }

    if (!QCoreApplication::instance())
        return {};
    const QDir appDir(QCoreApplication::applicationDirPath());
    if (windows) {
        const QStringList names = appDir.entryList({QStringLiteral("OpenFOAM-v*")}, QDir::Dirs,
                                                   QDir::Name | QDir::Reversed);
        return names.isEmpty() ? QString() : appDir.filePath(names.first());
    }
    const QFileInfo bashrc(appDir.filePath(QStringLiteral("../openfoam/etc/bashrc")));
    return bashrc.exists() ? bashrc.canonicalFilePath() : QString();
}

} // namespace

ConfigManager::ConfigManager(QObject *parent)
    : QObject(parent), m_theme(QStringLiteral("storm-dark"))
{
    init();
    load();
}

void ConfigManager::init()
{
    const QString configRoot = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    QString configDir = configRoot + "/STORM";
    QDir dir(configDir);
    if (!dir.exists()) {
        dir.mkpath(".");
    }
    m_configFilePath = configDir + "/config.json";
    m_recentFilePath = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
                       + QStringLiteral("/STORM/recent-projects.json");

    m_shippedOpenFoamPath = findShippedOpenFoam();

    // OpenFOAM installs in the usual places, newest first. OpenCFD/ESI releases
    // come first, so they are the default: STORM's workflow needs them.
    const QString homeDir = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    const auto bashrcsIn = [](const QString &parent, const QString &pattern) {
        QStringList bashrcs;
        const QDir dir(parent);
        const QStringList names = dir.entryList({pattern}, QDir::Dirs | QDir::NoDotAndDotDot,
                                                QDir::Name | QDir::Reversed);
        for (const QString &name : names) {
            const QString bashrc = dir.filePath(name + "/etc/bashrc");
            if (QFile::exists(bashrc))
                bashrcs.append(bashrc);
        }
        return bashrcs;
    };
    if (installedOpenFoamAllowed())
        m_openFoamPaths = bashrcsIn("/usr/lib/openfoam", "openfoam*")
                        + bashrcsIn(homeDir + "/OpenFOAM", "OpenFOAM-v*")
                        + bashrcsIn(homeDir + "/OpenFOAM", "OpenFOAM-[0-9]*");
    if (!m_openFoamPaths.isEmpty())
        m_openFoamPath = m_openFoamPaths.first();

    if (!m_openFoamPaths.isEmpty()) {
        emit openFoamPathsChanged();
    }

    m_paraviewPath = QStandardPaths::findExecutable(QStringLiteral("paraview"));
    m_projectsDirectory = homeDir + QStringLiteral("/STORM-Projects");
}

QString ConfigManager::theme() const
{
    return m_theme;
}

void ConfigManager::setTheme(const QString &theme)
{
    if (m_theme == theme)
        return;
    m_theme = theme;
    emit themeChanged();
    save();
}

QString ConfigManager::openFoamPath() const
{
    return m_openFoamPath;
}

void ConfigManager::setOpenFoamPath(const QString &openFoamPath)
{
    // Always keep the bashrc, whichever of the two forms was given
    QString path = openFoamPath.trimmed();
    if (FoamEnvironment::kNativeLayout == FoamEnvironment::Layout::Bashrc && QFileInfo(path).isDir())
        path = QDir(path).filePath(QStringLiteral("etc/bashrc"));

    if (m_openFoamPath == path)
        return;

    const QString error = validateOpenFoamPath(path);
    if (!error.isEmpty()) {
        emit openFoamPathValidationFailed(error);
        return;
    }

    m_openFoamPath = path;
    emit openFoamPathChanged();
    emit activeOpenFoamPathChanged();
    save();
}

QString ConfigManager::shippedOpenFoamVersion() const
{
    if (m_shippedOpenFoamPath.isEmpty())
        return {};
    // Without sourcing anything: <install>/META-INFO/api-info holds api=2606
    QDir root(QFileInfo(m_shippedOpenFoamPath).isDir() ? m_shippedOpenFoamPath
                                                       : QFileInfo(m_shippedOpenFoamPath).path() + "/..");
    QFile info(root.filePath(QStringLiteral("META-INFO/api-info")));
    if (info.open(QIODevice::ReadOnly | QIODevice::Text)) {
        static const QRegularExpression api(QStringLiteral("^api=(\\d+)"), QRegularExpression::MultilineOption);
        if (const auto match = api.match(QString::fromLatin1(info.readAll())); match.hasMatch())
            return QStringLiteral("v") + match.captured(1);
    }
    return {};
}

bool ConfigManager::installedOpenFoamAllowed() const
{
    return FoamEnvironment::kNativeLayout != FoamEnvironment::Layout::Windows;
}

bool ConfigManager::useShippedOpenFoam() const
{
    return !m_shippedOpenFoamPath.isEmpty() && (m_useShippedOpenFoam || !installedOpenFoamAllowed());
}

void ConfigManager::setCheckForUpdates(bool check)
{
    if (m_checkForUpdates == check)
        return;
    m_checkForUpdates = check;
    emit checkForUpdatesChanged();
    save();
}

void ConfigManager::setShowFrameRate(bool show)
{
    if (m_showFrameRate == show)
        return;
    m_showFrameRate = show;
    m_frameRateChosen = true;
    emit showFrameRateChanged();
    save();
}

void ConfigManager::setUseShippedOpenFoam(bool useShipped)
{
    if (m_useShippedOpenFoam == useShipped)
        return;
    m_useShippedOpenFoam = useShipped;
    emit activeOpenFoamPathChanged();
    save();
}

QString ConfigManager::activeOpenFoamPath() const
{
    return useShippedOpenFoam() ? m_shippedOpenFoamPath : m_openFoamPath;
}

bool ConfigManager::cfMeshAvailable() const { return hasOpenFoamProgram(QStringLiteral("cartesianMesh")); }

bool ConfigManager::hasOpenFoamProgram(const QString &program) const
{
    return FoamEnvironment::hasProgram(activeOpenFoamPath(), program);
}

QString ConfigManager::validateOpenFoamPath(const QString &path) const
{
    return foamInstallationProblem(FoamEnvironment(path));
}

QString ConfigManager::describeOpenFoam(const QString &path) const
{
    const FoamEnvironment environment(path);
    QStringList lines{QStringLiteral("OpenFOAM v%1 at %2").arg(environment.version().toString(), environment.root())};
    const QStringList programs = IForkAdapter::create(environment.variant())->requiredPrograms();
    for (const QString &program : programs)
        lines << environment.programPath(program);
    return lines.join(QLatin1Char('\n'));
}

QStringList ConfigManager::openFoamPaths() const
{
    return m_openFoamPaths;
}

QString ConfigManager::paraviewPath() const
{
    return m_paraviewPath;
}

void ConfigManager::setParaviewPath(const QString &path)
{
    // A path pasted from a terminal (`which paraview`) brings its newline
    const QString paraviewPath = path.trimmed();
    if (m_paraviewPath != paraviewPath) {
        m_paraviewPath = paraviewPath;
        emit paraviewPathChanged();
        save();
    }
}

QString ConfigManager::defaultProjectsDirectory()
{
    return QDir::homePath() + QStringLiteral("/STORM-Projects");
}

void ConfigManager::setProjectsDirectory(const QString &directory)
{
    const QString chosen = directory.trimmed().isEmpty() ? defaultProjectsDirectory()
                                                         : QDir::cleanPath(directory.trimmed());
    if (m_projectsDirectory == chosen)
        return;
    m_projectsDirectory = chosen;
    emit projectsDirectoryChanged();
    save();
}

bool ConfigManager::ensureProjectsDirectory() const
{
    return QDir().mkpath(m_projectsDirectory);
}

void ConfigManager::addRecentProject(const QString &filePath)
{
    if (filePath.isEmpty())
        return;
    const QString file = QFileInfo(filePath).absoluteFilePath();
    // Another STORM may have added some since
    loadRecentProjects({});
    if (!m_recentProjects.isEmpty() && m_recentProjects.first() == file)
        return;
    m_recentProjects.removeAll(file);
    m_recentProjects.prepend(file);
    // Kept even while missing (a drive not mounted), up to a limit
    constexpr int kMaxRecentProjects = 500;
    while (m_recentProjects.size() > kMaxRecentProjects)
        m_recentProjects.removeLast();
    saveRecentProjects();
    emit recentProjectsChanged();
}

void ConfigManager::loadRecentProjects(const QStringList &fromConfig)
{
    QFile file(m_recentFilePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (!fromConfig.isEmpty()) {
            m_recentProjects = fromConfig;
            saveRecentProjects();
        }
        return;
    }
    const QJsonArray list = QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("projects")).toArray();
    m_recentProjects.clear();
    for (const QJsonValue &project : list) {
        if (const QString path = project.toString(); !path.isEmpty() && !m_recentProjects.contains(path))
            m_recentProjects << path;
    }
}

void ConfigManager::saveRecentProjects() const
{
    QDir().mkpath(QFileInfo(m_recentFilePath).path());
    QSaveFile file(m_recentFilePath);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "Could not save the recent projects to" << m_recentFilePath;
        return;
    }
    QJsonObject json;
    json[QStringLiteral("projects")] = QJsonArray::fromStringList(m_recentProjects);
    file.write(QJsonDocument(json).toJson());
    if (!file.commit())
        qWarning() << "Could not save the recent projects to" << m_recentFilePath;
}

QVariantList ConfigManager::previousProjects() const
{
    QStringList files = m_recentProjects;
    const QDir root(m_projectsDirectory);
    for (const QString &name : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        // A project's file, or one from before .storm
        for (const char *suffix : {ProjectManager::kProjectSuffix, ProjectManager::kLegacyProjectSuffix}) {
            const QString file = root.filePath(name + QLatin1Char('/') + name + QLatin1Char('.') + QLatin1String(suffix));
            if (QFileInfo::exists(file)) {
                if (!files.contains(file))
                    files << file;
                break;
            }
        }
    }
    QList<QFileInfo> found;
    for (const QString &file : files) {
        if (QFileInfo info(file); info.isFile())
            found << info;
    }
    std::stable_sort(found.begin(), found.end(), [](const QFileInfo &a, const QFileInfo &b) {
        return a.lastModified() > b.lastModified();
    });
    QVariantList projects;
    for (const QFileInfo &info : found) {
        const QString preview = info.dir().filePath(QLatin1String(kProjectPreviewFile));
        projects.append(QVariantMap{
            {QStringLiteral("name"), info.completeBaseName()},
            {QStringLiteral("file"), info.absoluteFilePath()},
            {QStringLiteral("preview"), QFile::exists(preview) ? QUrl::fromLocalFile(preview).toString() : QString()},
            {QStringLiteral("modified"), info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))}});
    }
    return projects;
}

void ConfigManager::save()
{
    QJsonObject jsonObj;
    jsonObj["theme"] = m_theme;
    jsonObj["openFoamPath"] = m_openFoamPath;
    jsonObj["useShippedOpenFoam"] = m_useShippedOpenFoam;
    // Saved only once chosen, so the build's default holds until then
    if (m_showFrameRate != kFrameRateByDefault || m_frameRateChosen)
        jsonObj["showFrameRate"] = m_showFrameRate;
    jsonObj["checkForUpdates"] = m_checkForUpdates;
    jsonObj["paraviewPath"] = m_paraviewPath;
    jsonObj["projectsDirectory"] = m_projectsDirectory;

    QJsonDocument jsonDoc(jsonObj);
    QFile file(m_configFilePath);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(jsonDoc.toJson());
        file.close();
    } else {
        qWarning() << "Could not save config to" << m_configFilePath;
    }
}

void ConfigManager::load()
{
    QStringList fromConfig;
    QFile file(m_configFilePath);
    if (file.open(QIODevice::ReadOnly)) {
        QByteArray data = file.readAll();
        QJsonDocument jsonDoc = QJsonDocument::fromJson(data);
        QJsonObject jsonObj = jsonDoc.object();

        if (jsonObj.contains("theme")) {
            m_theme = jsonObj["theme"].toString();
            emit themeChanged();
        } else if (jsonObj.contains("isDarkMode")) {
            // migrate from old boolean dark-mode setting
            m_theme = jsonObj["isDarkMode"].toBool()
                          ? QStringLiteral("storm-dark")
                          : QStringLiteral("storm-light");
            emit themeChanged();
        }
        if (jsonObj.contains("openFoamPath")) {
            m_openFoamPath = jsonObj["openFoamPath"].toString();
            emit openFoamPathChanged();
        }
        m_useShippedOpenFoam = jsonObj["useShippedOpenFoam"].toBool(true);
        m_frameRateChosen = jsonObj.contains("showFrameRate");
        m_showFrameRate = jsonObj["showFrameRate"].toBool(kFrameRateByDefault);
        emit showFrameRateChanged();
        m_checkForUpdates = jsonObj["checkForUpdates"].toBool(true);
        emit checkForUpdatesChanged();
        emit activeOpenFoamPathChanged();
        if (jsonObj.contains("paraviewPath")) {
            m_paraviewPath = jsonObj["paraviewPath"].toString().trimmed();
            emit paraviewPathChanged();
        }
        if (jsonObj.contains("projectsDirectory")) {
            m_projectsDirectory = jsonObj["projectsDirectory"].toString();
            emit projectsDirectoryChanged();
        }
        // Kept in the cache now; an older config's list is carried over
        for (const QJsonValue &project : jsonObj["recentProjects"].toArray())
            fromConfig << project.toString();
        file.close();
    }
    loadRecentProjects(fromConfig);
}
