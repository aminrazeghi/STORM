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

class ConfigManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool isDarkMode READ isDarkMode WRITE setIsDarkMode NOTIFY isDarkModeChanged)
    Q_PROPERTY(QString openFoamPath READ openFoamPath WRITE setOpenFoamPath NOTIFY openFoamPathChanged)
    Q_PROPERTY(QStringList openFoamPaths READ openFoamPaths NOTIFY openFoamPathsChanged)
    Q_PROPERTY(QString paraviewPath READ paraviewPath WRITE setParaviewPath NOTIFY paraviewPathChanged)

public:
    explicit ConfigManager(QObject *parent = nullptr);

    bool isDarkMode() const;
    void setIsDarkMode(bool isDarkMode);

    QString openFoamPath() const;
    void setOpenFoamPath(const QString &openFoamPath);

    QStringList openFoamPaths() const;

    QString paraviewPath() const;
    void setParaviewPath(const QString &paraviewPath);

    Q_INVOKABLE void save();
    Q_INVOKABLE void load();
    Q_INVOKABLE QString validateOpenFoamPath(const QString &path) const;

signals:
    void isDarkModeChanged();
    void openFoamPathChanged();
    void openFoamPathsChanged();
    void paraviewPathChanged();
    void openFoamPathValidationFailed(const QString &error);

private:
    bool m_isDarkMode;
    QString m_openFoamPath;
    QStringList m_openFoamPaths;
    QString m_paraviewPath;
    QString m_configFilePath;

    void init();
};

#endif // CONFIGMANAGER_H
