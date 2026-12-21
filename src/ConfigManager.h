#ifndef CONFIGMANAGER_H
#define CONFIGMANAGER_H

#include <QObject>
#include <QSettings>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

// Beside a project's .storm file: what its 3D view looked like when last saved
inline constexpr char kProjectPreviewFile[] = "preview.png";

class ConfigManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
    Q_PROPERTY(QString openFoamPath READ openFoamPath WRITE setOpenFoamPath NOTIFY openFoamPathChanged)
    Q_PROPERTY(QStringList openFoamPaths READ openFoamPaths NOTIFY openFoamPathsChanged)
    // An OpenFOAM packaged with the app. It may not be there: developer builds have none
    Q_PROPERTY(QString shippedOpenFoamPath READ shippedOpenFoamPath CONSTANT)
    Q_PROPERTY(QString shippedOpenFoamVersion READ shippedOpenFoamVersion CONSTANT)
    // False on Windows, which only runs the shipped OpenFOAM for now
    Q_PROPERTY(bool installedOpenFoamAllowed READ installedOpenFoamAllowed CONSTANT)
    // A frame counter in the view's corner, for debugging; on by default in a debug build
    Q_PROPERTY(bool showFrameRate READ showFrameRate WRITE setShowFrameRate NOTIFY showFrameRateChanged)
    // Ask GitHub for a newer release when STORM starts (UpdateChecker); on by default
    Q_PROPERTY(bool checkForUpdates READ checkForUpdates WRITE setCheckForUpdates NOTIFY checkForUpdatesChanged)
    Q_PROPERTY(bool useShippedOpenFoam READ useShippedOpenFoam WRITE setUseShippedOpenFoam NOTIFY activeOpenFoamPathChanged)
    // The one in use: the shipped one if chosen and present, else openFoamPath
    Q_PROPERTY(QString activeOpenFoamPath READ activeOpenFoamPath NOTIFY activeOpenFoamPathChanged)
    // Whether the one in use has cfMesh, so cfMesh can be the meshing method
    Q_PROPERTY(bool cfMeshAvailable READ cfMeshAvailable NOTIFY activeOpenFoamPathChanged)
    Q_PROPERTY(QString paraviewPath READ paraviewPath WRITE setParaviewPath NOTIFY paraviewPathChanged)
    // Where new projects go. An empty value goes back to the default, ~/STORM-Projects
    Q_PROPERTY(QString projectsDirectory READ projectsDirectory WRITE setProjectsDirectory NOTIFY projectsDirectoryChanged)
    // The defaults Preferences' Restore page defaults goes back to
    Q_PROPERTY(QString defaultProjectsDirectory READ defaultProjectsDirectory CONSTANT)
    Q_PROPERTY(bool frameRateByDefault READ frameRateByDefault CONSTANT)
    // Where these settings are saved
    Q_PROPERTY(QString configFilePath READ configFilePath CONSTANT)

public:
    explicit ConfigManager(QObject *parent = nullptr);

    QString theme() const;
    void setTheme(const QString &theme);

    QString openFoamPath() const;
    void setOpenFoamPath(const QString &openFoamPath);

    QStringList openFoamPaths() const;

    QString shippedOpenFoamPath() const { return m_shippedOpenFoamPath; }
    QString shippedOpenFoamVersion() const;
    bool installedOpenFoamAllowed() const;
    // Whether the shipped OpenFOAM is in use
    bool showFrameRate() const { return m_showFrameRate; }
    static bool frameRateByDefault() { return kFrameRateByDefault; }
    QString configFilePath() const { return m_configFilePath; }
    static QString defaultProjectsDirectory();
    void setShowFrameRate(bool show);
    bool checkForUpdates() const { return m_checkForUpdates; }
    void setCheckForUpdates(bool check);
    bool useShippedOpenFoam() const;
    void setUseShippedOpenFoam(bool useShipped);
    QString activeOpenFoamPath() const;
    // Whether the active installation ships cartesianMesh. Looked for on disk, so it is
    // cheap to ask and does not source the installation
    bool cfMeshAvailable() const;
    // Whether the active installation has this program, found on disk without sourcing it
    Q_INVOKABLE bool hasOpenFoamProgram(const QString &program) const;

    QString paraviewPath() const;
    void setParaviewPath(const QString &paraviewPath);

    QString projectsDirectory() const { return m_projectsDirectory; }
    void setProjectsDirectory(const QString &directory);
    // Creates it if it is missing. False if it cannot be
    Q_INVOKABLE bool ensureProjectsDirectory() const;
    // Remembers a project opened or saved, wherever it is, in
    // <cache>/STORM/recent-projects.json (~/.cache/STORM on Linux)
    Q_INVOKABLE void addRecentProject(const QString &filePath);
    QString recentProjectsFilePath() const { return m_recentFilePath; }
    // Newest first, as {name, file, preview (a URL, empty if there is no screenshot),
    // modified}: remembered projects that still exist, and any
    // <projectsDirectory>/<name>/<name>.storm (or an older project's .foam)
    Q_INVOKABLE QVariantList previousProjects() const;

    Q_INVOKABLE void save();
    Q_INVOKABLE void load();
    // Why this installation cannot be used, or an empty string if it can
    Q_INVOKABLE QString validateOpenFoamPath(const QString &path) const;
    // Version and resolved program paths of an installation that passed validation
    Q_INVOKABLE QString describeOpenFoam(const QString &path) const;
    // A local path from a file dialog's URL
    Q_INVOKABLE QString localPath(const QUrl &url) const { return url.toLocalFile(); }

signals:
    void themeChanged();
    void showFrameRateChanged();
    void checkForUpdatesChanged();
    void openFoamPathChanged();
    void activeOpenFoamPathChanged();
    void openFoamPathsChanged();
    void paraviewPathChanged();
    void projectsDirectoryChanged();
    void recentProjectsChanged();
    void openFoamPathValidationFailed(const QString &error);

private:
    QString m_theme;
    QString m_openFoamPath;
    QString m_shippedOpenFoamPath;
    bool m_useShippedOpenFoam = true;
#ifdef QT_DEBUG
    static constexpr bool kFrameRateByDefault = true;
#else
    static constexpr bool kFrameRateByDefault = false;
#endif
    bool m_showFrameRate = kFrameRateByDefault;
    bool m_frameRateChosen = false;
    bool m_checkForUpdates = true;
    QStringList m_openFoamPaths;
    QString m_paraviewPath;
    QString m_projectsDirectory;
    QStringList m_recentProjects;
    QString m_configFilePath;
    QString m_recentFilePath;

    void init();
    // The cache's list, or the config's from before it, carried over
    void loadRecentProjects(const QStringList &fromConfig);
    void saveRecentProjects() const;
};

#endif // CONFIGMANAGER_H
