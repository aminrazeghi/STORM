#include "ConfigManager.h"
#include "cfdengine/FoamEnvironment.h"
#include "cfdengine/FoamVariant.h"

#include <QCoreApplication>
#include <QDebug>
#include <QFileInfo>
#include <QRegularExpression>

namespace {

// RYUJIN_SHIPPED_OPENFOAM (an installation directory) overrides where the
// packaging scripts put it: <app>/../openfoam, or <app>/OpenFOAM-v* on Windows
QString findShippedOpenFoam() {
#ifdef Q_OS_WIN
    const bool windows = true;
#else
    const bool windows = false;
#endif
    const QString relativeBashrc = QStringLiteral("etc/bashrc");
    const QString override = qEnvironmentVariable("RYUJIN_SHIPPED_OPENFOAM");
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
    : QObject(parent), m_theme(QStringLiteral("catppuccin"))
{
    init();
    load();
}

void ConfigManager::init()
{
    const QString configRoot = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    QString configDir = configRoot + "/Ryujin";
    QDir dir(configDir);
    if (!dir.exists()) {
        dir.mkpath(".");
    }
    m_configFilePath = configDir + "/config.json";

    // The app was previously named STORM: carry existing settings over once
    if (!QFile::exists(m_configFilePath)) {
        const QString legacyConfig = configRoot + "/STORM/config.json";
        if (QFile::exists(legacyConfig)) {
            QFile::copy(legacyConfig, m_configFilePath);
        }
    }


    m_shippedOpenFoamPath = findShippedOpenFoam();

    // OpenFOAM installs in the usual places, newest first. OpenCFD/ESI releases
    // come first, so they are the default: Ryujin's workflow needs them.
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

QString ConfigManager::validateOpenFoamPath(const QString &path) const
{
    return foamInstallationProblem(FoamEnvironment(path));
}

QString ConfigManager::describeOpenFoam(const QString &path) const
{
    const FoamEnvironment environment(path);
    QStringList lines{QStringLiteral("OpenFOAM v%1 at %2").arg(environment.version().toString(), environment.root())};
    const QStringList programs = IFoamVariant::create(environment.variant())->requiredPrograms();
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

void ConfigManager::setParaviewPath(const QString &paraviewPath)
{
    if (m_paraviewPath != paraviewPath) {
        m_paraviewPath = paraviewPath;
        emit paraviewPathChanged();
        save();
    }
}

void ConfigManager::save()
{
    QJsonObject jsonObj;
    jsonObj["theme"] = m_theme;
    jsonObj["openFoamPath"] = m_openFoamPath;
    jsonObj["useShippedOpenFoam"] = m_useShippedOpenFoam;
    jsonObj["paraviewPath"] = m_paraviewPath;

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
                          ? QStringLiteral("catppuccin")
                          : QStringLiteral("catppuccin-latte");
            emit themeChanged();
        }
        if (jsonObj.contains("openFoamPath")) {
            m_openFoamPath = jsonObj["openFoamPath"].toString();
            emit openFoamPathChanged();
        }
        m_useShippedOpenFoam = jsonObj["useShippedOpenFoam"].toBool(true);
        emit activeOpenFoamPathChanged();
        if (jsonObj.contains("paraviewPath")) {
            m_paraviewPath = jsonObj["paraviewPath"].toString();
            emit paraviewPathChanged();
        }
        file.close();
    }
}
