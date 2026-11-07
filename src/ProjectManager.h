#ifndef PROJECTMANAGER_H
#define PROJECTMANAGER_H

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include "cfdengine/CaseModel.h"

class ProjectManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString projectName READ projectName NOTIFY projectNameChanged)
    Q_PROPERTY(QString filePath    READ filePath    NOTIFY filePathChanged)
    Q_PROPERTY(bool    isModified  READ isModified  NOTIFY isModifiedChanged)
    Q_PROPERTY(bool    hasProject  READ hasProject  NOTIFY filePathChanged)
    Q_PROPERTY(QString solver      READ solver      NOTIFY solverChanged)
    Q_PROPERTY(QString caseDirectory READ caseDirectory NOTIFY filePathChanged)
    Q_PROPERTY(bool    hasCase     READ hasCase     NOTIFY filePathChanged)

public:
    explicit ProjectManager(QObject *parent = nullptr);
    static ProjectManager &instance();

    QString projectName() const { return m_projectName; }
    QString filePath()    const { return m_filePath; }
    bool    isModified()  const { return m_modified; }
    bool    hasProject()  const { return !m_filePath.isEmpty(); }
    QString solver()      const { return m_case.solver; }
    // Absolute path of the project's OpenFOAM case; empty if it has none
    QString caseDirectory() const;
    // Where a screenshot of the project belongs; empty with no project open
    Q_INVOKABLE QString previewImagePath() const;
    bool    hasCase()     const;
    const CaseModel &caseModel() const { return m_case; }

    void setBlockMesh(const BlockMeshSettings &settings);
    void setImportedMesh(const ImportedMesh &mesh);
    void setSnappy(const SnappySettings &settings);
    void setCfMesh(const CfMeshSettings &settings);
    void setMeshMethod(const QString &method);
    void setMeshingMethod(MeshingMethod method);
    // The patches of an STL, by its base name. An empty list removes them.
    void setStlPatches(const QString &id, const QVector<StlPatch> &patches);
    // The case's regions and their physics settings; there is always at least one
    void setRegions(const QVector<Region> &regions);
    void recordGeneratedFile(const QString &relativePath, const QString &hash);

    // Copies an imported STL into <project>/geometry and lists it in the project
    // file, replacing one of the same name. With no project open, it waits for
    // the next newProject.
    Q_INVOKABLE bool addGeometry(const QString &sourcePath);
    // Unlists it, so it is not loaded again. The copy stays on disk.
    Q_INVOKABLE void removeGeometry(const QString &id);
    // Renames the file in geometry/, keeping its extension, and saves. Refused, with
    // errorOccurred, for a name that cannot name a file or is taken.
    bool renameGeometry(const QString &id, const QString &newId);
    // Absolute paths of the project's STL files that exist
    Q_INVOKABLE QStringList geometryFiles() const;

    // Called from QML
    // Creates <parentDir>/<name>/<name>.foam and the case in <parentDir>/<name>/case
    Q_INVOKABLE bool newProject(const QString &parentDir,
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
    void geometryChanged();
    void errorOccurred(const QString &message);

private:
    QJsonObject toJson() const;
    bool        fromJson(const QJsonObject &obj);
    bool        writeToFile(const QString &path);
    void        markModified();
    bool        storeGeometry(const QString &sourcePath);
    QString     geometryPath(const QString &relativePath) const;

    QString   m_projectName;
    QString   m_filePath;
    CaseModel m_case;
    QStringList m_pendingGeometry;  // imported before any project was open
    QJsonObject m_document;   // as last read: keeps entries this version doesn't know
    QDateTime m_createdAt;
    bool      m_modified = false;
};

#endif // PROJECTMANAGER_H
