#ifndef PROJECTMANAGER_H
#define PROJECTMANAGER_H

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QUrl>
#include <QString>
#include <QVariantList>

#include "cfdengine/CaseModel.h"

class History;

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
    // The directory of the project file; empty with no project open
    QString projectDirectory() const;
    const CaseModel &caseModel() const { return m_case; }

    void setBlockMesh(const BlockMeshSettings &settings);
    void setImportedMesh(const ImportedMesh &mesh);
    void setSnappy(const SnappySettings &settings);
    void setCfMesh(const CfMeshSettings &settings);
    void setMeshMethod(const QString &method);
    void setMeshingMethod(MeshingMethod method);
    void setRenumberMesh(bool renumber);
    // The patches of an STL, by its base name. An empty list removes them.
    void setStlPatches(const QString &id, const QVector<StlPatch> &patches);
    // The case's physics: its scope tree, values, materials, and run steps' state
    void setSetup(const CaseSetup &setup);
    void recordGeneratedFile(const QString &relativePath, const QString &hash);
    // The project file as it would be saved
    QJsonObject document() const { return toJson(); }
    // Puts entries of the document back, by path ("geometry", "snappyHexMesh/location"):
    // each path to its value in entries, or removed if entries has none, then saves.
    // For undo.
    bool restoreDocument(const QStringList &paths, const QJsonObject &entries);
    // Undo history: STL imports from the UI go through it (see importGeometry)
    void setHistory(History *history) { m_history = history; }

    // Copies an imported STL into <project>/geometry and lists it in the project
    // file, replacing one of the same name. With no project open, it waits for
    // the next newProject.
    Q_INVOKABLE bool addGeometry(const QString &sourcePath);
    // addGeometry as an operation of the undo history: an import from the UI
    Q_INVOKABLE bool importGeometry(const QString &sourcePath);
    // Unlists it, so it is not loaded again. The copy stays on disk.
    Q_INVOKABLE void removeGeometry(const QString &id);
    // Renames the file in geometry/, keeping its extension, and saves. Refused, with
    // errorOccurred, for a name that cannot name a file or is taken.
    bool renameGeometry(const QString &id, const QString &newId);
    // Absolute paths of the project's STL files that exist
    Q_INVOKABLE QStringList geometryFiles() const;

    // Called from QML
    // Creates <parentDir>/<name>/<name>.foam and the case in <parentDir>/<name>/case.
    // The process counts are snappyHexMesh's and the solver's; 1 runs serially.
    // writeSettings holds WriteSettings' choices, {key: value}; others are defaults.
    // Why newProject would refuse <parentDir>/<name>, or an empty string
    static QString newProjectProblem(const QString &parentDir, const QString &name);
    Q_INVOKABLE bool newProject(const QString &parentDir,
                                const QString &name,
                                const QString &solver,
                                int meshProcessors = 1,
                                int solverProcessors = 1,
                                const QVariantMap &writeSettings = {});
    // The bundled examples (ExampleProjects::list), for the welcome screen
    Q_INVOKABLE QVariantList examples() const;
    // A new project in parentDir named after the example (vortexShed, vortexShed_2, ...),
    // its case a copy of the example's; exampleCreated follows projectOpened
    Q_INVOKABLE bool newProjectFromExample(const QString &parentDir, const QString &id);
    // Where the examples are read from: tests use a folder of their own
    void setExamplesRoot(const QString &root) { m_examplesRoot = root; }
    Q_INVOKABLE bool openProject(const QString &filePath);
    // The folder holding a project file (the open project's with none given), as a URL
    // for Qt.openUrlExternally
    Q_INVOKABLE QUrl folderUrl(const QString &filePath = QString()) const;
    // Opens the system's terminal in the folder of a project file (the open project's
    // with none given), with OpenFOAM loaded when openFoamPath (an install's directory or
    // its etc/bashrc) has one; reports an error when no terminal could be started
    Q_INVOKABLE bool openTerminal(const QString &filePath = QString(), const QString &openFoamPath = QString());
    // Moves a project's folder to the Trash, or deletes it with permanently. Refused for
    // the open project, and for a project file not in a folder of its own name
    // (<name>/<name>.foam), whose folder may hold other things. A folder that cannot go
    // to the Trash (a disk without one) is reported by trashFailed, not as an error.
    Q_INVOKABLE bool deleteProject(const QString &filePath, bool permanently = false);
    Q_INVOKABLE bool saveProject();
    Q_INVOKABLE bool saveProjectAs(const QString &filePath);
    Q_INVOKABLE void setSolver(const QString &solver);

    Q_INVOKABLE bool isDebugBuild() const;

signals:
    // A project made from an example is open; mesh is how its mesh is made ("blockMesh")
    void exampleCreated(const QString &mesh);
    void projectNameChanged();
    void filePathChanged();
    void isModifiedChanged();
    void solverChanged();
    void projectOpened();
    void projectSaved();
    void geometryChanged();
    void errorOccurred(const QString &message);
    void trashFailed(const QString &filePath);

private:
    bool createProject(const QString &parentDir, const QString &name, const QString &solver, int meshProcessors,
                       int solverProcessors, const QVariantMap &writeSettings, const QString &exampleFolder);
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
    QString m_examplesRoot = QString::fromLatin1(":/storm/examples");
    QJsonObject m_document;   // as last read: keeps entries this version doesn't know
    QDateTime m_createdAt;
    bool      m_modified = false;
    History  *m_history = nullptr;
};

#endif // PROJECTMANAGER_H
