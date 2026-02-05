#include "ConfigManager.h"
#include <QDebug>
#include <QProcess>

ConfigManager::ConfigManager(QObject *parent)
    : QObject(parent), m_isDarkMode(false)
{
    init();
    load();
}

void ConfigManager::init()
{
    QString configDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/STORM";
    QDir dir(configDir);
    if (!dir.exists()) {
        dir.mkpath(".");
    }
    m_configFilePath = configDir + "/config.json";


    // check if openfoam exits in ~/OpenFOAM/OpenFOAM-{version_number=v2312 or v2406 or v2412 or v2506 or v2512}/etc/bashrc or /usr/lib/openfoam/openfoam{version number} or ~/OpenFOAM/OpenFOAM-{version_number=10,11,12,13}
    QString homeDir = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    QStringList candidateOpenFoamPaths = {
        homeDir + "/OpenFOAM/OpenFOAM-10/etc/bashrc",
        homeDir + "/OpenFOAM/OpenFOAM-11/etc/bashrc",
        homeDir + "/OpenFOAM/OpenFOAM-12/etc/bashrc",
        homeDir + "/OpenFOAM/OpenFOAM-13/etc/bashrc",
        homeDir + "/OpenFOAM/OpenFOAM-v2306/etc/bashrc",
        homeDir + "/OpenFOAM/OpenFOAM-v2312/etc/bashrc",
        homeDir + "/OpenFOAM/OpenFOAM-v2406/etc/bashrc",
        homeDir + "/OpenFOAM/OpenFOAM-v2412/etc/bashrc",
        homeDir + "/OpenFOAM/OpenFOAM-v2506/etc/bashrc",
        homeDir + "/OpenFOAM/OpenFOAM-v2512/etc/bashrc",
        "/usr/lib/openfoam/openfoam2312",
        "/usr/lib/openfoam/openfoam2406",
        "/usr/lib/openfoam/openfoam2412",
        "/usr/lib/openfoam/openfoam2506",
        "/usr/lib/openfoam/openfoam2512",
        "/usr/lib/openfoam/openfoam10",
        "/usr/lib/openfoam/openfoam11",
        "/usr/lib/openfoam/openfoam12",
        "/usr/lib/openfoam/openfoam13",
    };

    for (const QString &path : candidateOpenFoamPaths) {
        if (QFile::exists(path)) {
            m_openFoamPaths.append(path);
            if (m_openFoamPath.isEmpty()) {
                m_openFoamPath = path;
            }
        }
    }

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

bool ConfigManager::isDarkMode() const
{
    return m_isDarkMode;
}

void ConfigManager::setIsDarkMode(bool isDarkMode)
{
    if (m_isDarkMode != isDarkMode) {
        m_isDarkMode = isDarkMode;
        emit isDarkModeChanged();
        save();
    }
}

QString ConfigManager::openFoamPath() const
{
    return m_openFoamPath;
}

void ConfigManager::setOpenFoamPath(const QString &openFoamPath)
{
    if (m_openFoamPath != openFoamPath) {
        m_openFoamPath = openFoamPath;
        emit openFoamPathChanged();
        save();
    }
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
    jsonObj["isDarkMode"] = m_isDarkMode;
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

        if (jsonObj.contains("isDarkMode")) {
            m_isDarkMode = jsonObj["isDarkMode"].toBool();
            emit isDarkModeChanged();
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
