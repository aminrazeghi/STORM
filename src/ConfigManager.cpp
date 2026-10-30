#include "ConfigManager.h"
#include <QDebug>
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
    if (m_openFoamPath == openFoamPath)
        return;

    const QString error = validateOpenFoamPath(openFoamPath);
    if (!error.isEmpty()) {
        emit openFoamPathValidationFailed(error);
        return;
    }

    m_openFoamPath = openFoamPath;
    emit openFoamPathChanged();
    save();
}

QString ConfigManager::validateOpenFoamPath(const QString &path) const
{
    if (path.trimmed().isEmpty())
        return QStringLiteral("Path cannot be empty.");

    const QString bashrc = path ;
    if (!QFile::exists(bashrc))
        return QStringLiteral("Not a valid OpenFOAM installation: etc/bashrc not found in\n") + path;

    static const QStringList kRequired = {
        QStringLiteral("blockMesh"),
        QStringLiteral("simpleFoam"),
        QStringLiteral("pimpleFoam"),
        // QStringLiteral("decomposePar"),
        // QStringLiteral("checkMesh"),
        // QStringLiteral("foamToVTK"),
    };

    // Source bashrc then verify every required command is on PATH.
    QString script = QStringLiteral("source ") + bashrc + QStringLiteral(" 2>/dev/null");
    for (const QString &cmd : kRequired)
        script += QStringLiteral(" && command -v ") + cmd + QStringLiteral(" >/dev/null 2>&1");

	qDebug() << "script: " << script << "\n";
	qDebug() << "bashrc: " << bashrc << "\n";
    QProcess proc;
    proc.start(QStringLiteral("bash"), {QStringLiteral("-c"), script});
    if (!proc.waitForFinished(15000))
        return QStringLiteral("Validation timed out while sourcing etc/bashrc.");

    if (proc.exitCode() != 0) {
        // Find the first missing command to give a precise error.
        for (const QString &cmd : kRequired) {
            QProcess check;
            check.start(QStringLiteral("bash"),
                        {QStringLiteral("-c"),
                         QStringLiteral("source \"") + bashrc +
                         QStringLiteral("\" 2>/dev/null && command -v ") + cmd +
                         QStringLiteral(" >/dev/null 2>&1")});
            check.waitForFinished(10000);
            if (check.exitCode() != 0)
                return QStringLiteral("Command '") + cmd +
                       QStringLiteral("' not found after sourcing etc/bashrc.\n"
                                      "Is this a complete OpenFOAM installation?");
        }
        return QStringLiteral("OpenFOAM environment could not be sourced correctly.");
    }

    return QString();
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
