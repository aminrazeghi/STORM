#include "ConfigManager.h"
#include "cfdengine/FoamEnvironment.h"
#include "cfdengine/FoamVariant.h"

#include <QDebug>
#include <QFileInfo>
#include <QProcess>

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
    m_openFoamPaths = bashrcsIn("/usr/lib/openfoam", "openfoam*")
                    + bashrcsIn(homeDir + "/OpenFOAM", "OpenFOAM-v*")
                    + bashrcsIn(homeDir + "/OpenFOAM", "OpenFOAM-[0-9]*");
    if (!m_openFoamPaths.isEmpty())
        m_openFoamPath = m_openFoamPaths.first();

    if (!m_openFoamPaths.isEmpty()) {
        emit openFoamPathsChanged();
    }

    //
    QProcess process;
    process.start("which", QStringList() << "paraview");
    process.waitForFinished();
    // if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
    // {
    //     m_paraviewPath = "";
    // }
    m_paraviewPath = process.readAllStandardOutput();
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
    if (QFileInfo(path).isDir())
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
    save();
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
        if (jsonObj.contains("paraviewPath")) {
            m_paraviewPath = jsonObj["paraviewPath"].toString();
            emit paraviewPathChanged();
        }
        file.close();
    }
}
