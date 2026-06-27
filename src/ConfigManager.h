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
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
    Q_PROPERTY(QString openFoamPath READ openFoamPath WRITE setOpenFoamPath NOTIFY openFoamPathChanged)
    Q_PROPERTY(QStringList openFoamPaths READ openFoamPaths NOTIFY openFoamPathsChanged)
    Q_PROPERTY(QString paraviewPath READ paraviewPath WRITE setParaviewPath NOTIFY paraviewPathChanged)

public:
    explicit ConfigManager(QObject *parent = nullptr);

    QString theme() const;
    void setTheme(const QString &theme);

    QString openFoamPath() const;
    void setOpenFoamPath(const QString &openFoamPath);

    QStringList openFoamPaths() const;

    QString paraviewPath() const;
    void setParaviewPath(const QString &paraviewPath);

    Q_INVOKABLE void save();
    Q_INVOKABLE void load();
    Q_INVOKABLE QString validateOpenFoamPath(const QString &path) const;

signals:
    void themeChanged();
    void openFoamPathChanged();
    void openFoamPathsChanged();
    void paraviewPathChanged();
    void openFoamPathValidationFailed(const QString &error);

private:
    QString m_theme;
    QString m_openFoamPath;
    QStringList m_openFoamPaths;
    QString m_paraviewPath;
    QString m_configFilePath;

    void init();
};

#endif // CONFIGMANAGER_H
