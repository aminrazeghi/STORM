#ifndef CONFIGMANAGER_H
#define CONFIGMANAGER_H

#include <QObject>
#include <QSettings>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

class ConfigManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool isDarkMode READ isDarkMode WRITE setIsDarkMode NOTIFY isDarkModeChanged)
    Q_PROPERTY(QString openFoamPath READ openFoamPath WRITE setOpenFoamPath NOTIFY openFoamPathChanged)
    Q_PROPERTY(QString paraviewPath READ paraviewPath WRITE setParaviewPath NOTIFY paraviewPathChanged)

public:
    explicit ConfigManager(QObject *parent = nullptr);

    bool isDarkMode() const;
    void setIsDarkMode(bool isDarkMode);

    QString openFoamPath() const;
    void setOpenFoamPath(const QString &openFoamPath);

    QString paraviewPath() const;
    void setParaviewPath(const QString &paraviewPath);

    Q_INVOKABLE void save();
    Q_INVOKABLE void load();

signals:
    void isDarkModeChanged();
    void openFoamPathChanged();
    void paraviewPathChanged();

private:
    bool m_isDarkMode;
    QString m_openFoamPath;
    QString m_paraviewPath;
    QString m_configFilePath;

    void init();
};

#endif // CONFIGMANAGER_H
