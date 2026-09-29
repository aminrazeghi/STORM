#ifndef PROJECTMANAGER_H
#define PROJECTMANAGER_H

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QString>

class ProjectManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString projectName READ projectName NOTIFY projectNameChanged)
    Q_PROPERTY(QString filePath    READ filePath    NOTIFY filePathChanged)
    Q_PROPERTY(bool    isModified  READ isModified  NOTIFY isModifiedChanged)
    Q_PROPERTY(bool    hasProject  READ hasProject  NOTIFY filePathChanged)
    Q_PROPERTY(QString solver      READ solver      NOTIFY solverChanged)

public:
    explicit ProjectManager(QObject *parent = nullptr);
    static ProjectManager &instance();

    QString projectName() const { return m_projectName; }
    QString filePath()    const { return m_filePath; }
    bool    isModified()  const { return m_modified; }
    bool    hasProject()  const { return !m_filePath.isEmpty(); }
    QString solver()      const { return m_solver; }

    // Called from QML
    Q_INVOKABLE bool newProject(const QString &dirPath,
                                const QString &name,
                                const QString &solver);
    Q_INVOKABLE bool openProject(const QString &filePath);
    Q_INVOKABLE bool saveProject();
    Q_INVOKABLE bool saveProjectAs(const QString &filePath);
    Q_INVOKABLE void setSolver(const QString &solver);

    Q_INVOKABLE bool isDebugBuild() const;

signals:
    void projectNameChanged();
    void filePathChanged();
    void isModifiedChanged();
    void solverChanged();
    void projectOpened();
    void projectSaved();
    void errorOccurred(const QString &message);

private:
    QJsonObject toJson() const;
    bool        fromJson(const QJsonObject &obj);
    bool        writeToFile(const QString &path);
    void        markModified();

    QString   m_projectName;
    QString   m_filePath;
    QString   m_solver;
    QDateTime m_createdAt;
    bool      m_modified = false;
};

#endif // PROJECTMANAGER_H
