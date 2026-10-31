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
    Q_PROPERTY(bool useShippedOpenFoam READ useShippedOpenFoam WRITE setUseShippedOpenFoam NOTIFY activeOpenFoamPathChanged)
    // The one in use: the shipped one if chosen and present, else openFoamPath
    Q_PROPERTY(QString activeOpenFoamPath READ activeOpenFoamPath NOTIFY activeOpenFoamPathChanged)
    Q_PROPERTY(QString paraviewPath READ paraviewPath WRITE setParaviewPath NOTIFY paraviewPathChanged)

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
    bool useShippedOpenFoam() const;
    void setUseShippedOpenFoam(bool useShipped);
    QString activeOpenFoamPath() const;

    QString paraviewPath() const;
    void setParaviewPath(const QString &paraviewPath);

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
    void openFoamPathChanged();
    void activeOpenFoamPathChanged();
    void openFoamPathsChanged();
    void paraviewPathChanged();
    void openFoamPathValidationFailed(const QString &error);

private:
    QString m_theme;
    QString m_openFoamPath;
    QString m_shippedOpenFoamPath;
    bool m_useShippedOpenFoam = true;
    QStringList m_openFoamPaths;
    QString m_paraviewPath;
    QString m_configFilePath;

    void init();
};

#endif // CONFIGMANAGER_H
