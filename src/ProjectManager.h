#ifndef PROJECTMANAGER_H
#define PROJECTMANAGER_H

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <memory>
#include <functional>
#include <QUrl>
#include <QString>
#include <QVariantList>

#include "cfdengine/CaseModel.h"

class History;
class Operation;

class ProjectManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString projectName READ projectName NOTIFY projectNameChanged)
    Q_PROPERTY(QString filePath    READ filePath    NOTIFY filePathChanged)
    Q_PROPERTY(bool    isModified  READ isModified  NOTIFY isModifiedChanged)
    // Changed since it was opened, created, or saved by the user (Save, Save As), though
    // most edits are saved at once: what closing asks about
    Q_PROPERTY(bool    hasChangesSinceSave READ hasChangesSinceSave NOTIFY hasChangesSinceSaveChanged)
    Q_PROPERTY(bool    hasProject  READ hasProject  NOTIFY filePathChanged)
    Q_PROPERTY(QString solver      READ solver      NOTIFY solverChanged)
    Q_PROPERTY(QString caseDirectory READ caseDirectory NOTIFY filePathChanged)
    Q_PROPERTY(bool    hasCase     READ hasCase     NOTIFY filePathChanged)
    // The STEP parts and fluid domains, each {id, kind, source, meshed, converted
    // (its STL is up to date), file (absolute), ports: [name, ...]}
    Q_PROPERTY(QVariantList cadItems READ cadItems NOTIFY cadChanged)
    // The STLs and CAD items left out of meshing and the physics, by id
    Q_PROPERTY(QStringList suppressed READ suppressed NOTIFY suppressionChanged)

public:
    // A project's file: <name>.storm, JSON. Projects from before it have <name>.foam, which
    // opens and is renamed to .storm (unless one is there already).
    static constexpr const char *kProjectSuffix = "storm";
    static constexpr const char *kLegacyProjectSuffix = "foam";
    // Whether a path names a project file by its extension, .storm or the older .foam (a
    // case's case.foam marker too: read it to tell)
    static bool isProjectFileName(const QString &path);

    explicit ProjectManager(QObject *parent = nullptr);
    static ProjectManager &instance();

    QString projectName() const { return m_projectName; }
    QString filePath()    const { return m_filePath; }
    bool    isModified()  const { return m_modified; }
    bool    hasChangesSinceSave() const { return m_changedSinceSave; }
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
    // One meshing setting, by its expression key (MeshParameters)
    void setMeshNumber(const QString &key, double value);
    void setMeshMethod(const QString &method);
    void setMeshingMethod(MeshingMethod method);
    void setRenumberMesh(bool renumber);
    // The patches of an STL, by its base name. An empty list removes them.
    void setStlPatches(const QString &id, const QVector<StlPatch> &patches);
    // The case's physics: its scope tree, values, materials, and run steps' state
    void setSetup(const CaseSetup &setup);
    // An empty hash forgets the file, which is then not STORM's
    void recordGeneratedFile(const QString &relativePath, const QString &hash);
    // The project file as it would be saved
    QJsonObject document() const { return toJson(); }
    // Puts entries of the document back, by path ("geometry", "snappyHexMesh/location"):
    // each path to its value in entries, or removed if entries has none, then saves.
    // For undo.
    bool restoreDocument(const QStringList &paths, const QJsonObject &entries);
    // Undo history: STL imports from the UI go through it (see importGeometry)
    void setHistory(History *history) { m_history = history; }
    // An action as an operation of the undo history, or alone without one
    bool runOperation(std::unique_ptr<Operation> operation, const std::function<bool()> &action);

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
    // Those not suppressed: what meshing reads
    QStringList meshedGeometryFiles() const;
    // Suppressed geometry is left out of meshing, and so of the physics: an STL by its
    // base name, or a CAD item (not meshed) with the STL it became, which has its id
    QStringList suppressed() const;
    Q_INVOKABLE bool isSuppressed(const QString &id) const;
    // An STL's is saved in the project; a CAD item's is setCadMeshed
    Q_INVOKABLE void setSuppressed(const QString &id, bool suppressed);

    // ── CAD: STEP parts kept as they are, and the fluid domains extracted from them ──
    QVariantList cadItems() const;
    // The item of that id, or none
    const CadItem *cadItem(const QString &id) const;
    // Absolute path of a project file given relative to the project file
    QString projectPath(const QString &relativePath) const { return geometryPath(relativePath); }
    // Copies a STEP file into <project>/geometry and lists it as a part, replacing one of
    // the same name, as an operation of the undo history. With no project open, it waits
    // for the next newProject.
    Q_INVOKABLE bool importCad(const QString &sourcePath);
    // Unlists it; its files stay. A fluid's part is meshed again.
    Q_INVOKABLE void removeCad(const QString &id);
    // Whether it is turned into an STL and meshed
    Q_INVOKABLE void setCadMeshed(const QString &id, bool meshed);
    // The items to turn into STLs before meshing: meshed, and with no STL listed in the
    // project, or one made from other files
    Q_INVOKABLE QStringList cadPendingConversion() const;
    // wanted, or wanted_2, ...: no STL, CAD item, or file in geometry/ has it
    QString uniqueGeometryId(const QString &wanted) const;
    // A part of sourceId cut by a plane (MeshWorkflow::splitGeometry), not as an operation of
    // its own: the STL joins the project with its patches, or the CAD item's files are copied
    // in as addFluidDomain's are (item.kind kept); the source is suppressed
    bool addSplitStl(const QString &sourceId, const QString &stlPath, const QVector<StlPatch> &patches);
    bool addSplitCad(const QString &sourceId, const CadItem &item, const QString &directory, QString *error);
    // Several parts of sourceId's at once (its bodies apart), one save
    bool addSplitCads(const QString &sourceId, const QVector<CadItem> &items, const QString &directory, QString *error);
    // The item's STEP file replaced by file (its bodies edited): not an operation by itself,
    // MeshWorkflow::editCadBodies' is. Its STL, if it has one, is then older than it
    bool replaceCadFile(const QString &id, const QString &file, QString *error);
    // The item's STEP file replaced by file, turned by rotation from what it was
    // (MeshWorkflow::turnCad's operation); its turn since import follows
    bool turnCadFile(const QString &id, const QString &file, const std::array<double, 9> &rotation, QString *error);
    // A hash of the item's STEP file and ports, to tell whether its STL is up to date
    QString cadHash(const CadItem &item) const;
    // A fluid domain extracted from the part `fluid.source`, from files in directory
    // (<fluid.id>.step, and each port as ports/<name>.step): copied into geometry/,
    // replacing a fluid of that name, listed, and the part no longer meshed. An operation
    // of the undo history.
    bool addFluidDomain(const CadItem &fluid, const QString &directory, QString *error);
    // The item's STL, made from it with these patches: listed in geometry (the file is
    // copied as addGeometry does) and recorded as up to date. Not an operation by itself:
    // MeshWorkflow's conversion is.
    bool adoptCadStl(const QString &id, const QString &stlPath, const QVector<StlPatch> &patches);
    // Several at once, saved and signalled once: 42 parts adopted one by one saved the
    // project 84 times, and each geometryChanged reloaded every STL listed so far
    struct CadStl {
        QString id;
        QString stlPath;
        QVector<StlPatch> patches;
    };
    // The ids adopted; those that could not be are left out
    QStringList adoptCadStls(const QVector<CadStl> &stls);

    // Called from QML
    // Creates <parentDir>/<name>/<name>.storm and the case in <parentDir>/<name>/case.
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
    // its case a copy of the example's; exampleCreated follows projectOpened. Its meshing
    // and solver process counts, 0 keeping the example's own
    Q_INVOKABLE bool newProjectFromExample(const QString &parentDir, const QString &id, int meshProcessors = 0,
                                           int solverProcessors = 0);
    // The processor cores of this machine, as Qt counts them
    Q_INVOKABLE int processorCount() const;
    // Where the examples are read from: tests use a folder of their own
    void setExamplesRoot(const QString &root) { m_examplesRoot = root; }
    // The last example created whose mesh is imported: {format, file (absolute), scale},
    // for MeshWorkflow on exampleCreated("import"); empty for another
    QVariantMap exampleMeshImport() const { return m_exampleMeshImport; }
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
    // (<name>/<name>.storm), whose folder may hold other things. A folder that cannot go
    // to the Trash (a disk without one) is reported by trashFailed, not as an error.
    Q_INVOKABLE bool deleteProject(const QString &filePath, bool permanently = false);
    Q_INVOKABLE bool saveProject();
    Q_INVOKABLE bool saveProjectAs(const QString &filePath);
    // The user's Save: saves, and what closing compares with is now this
    Q_INVOKABLE bool saveChanges();
    // Don't Save: the project file as it was when opened, created, or last saved by the
    // user, keeping what describes the files on disk (generatedFiles, meshMethod,
    // importedMesh, the steps' hashes), as the case and mesh written since stay
    Q_INVOKABLE bool discardChanges();
    Q_INVOKABLE void setSolver(const QString &solver);

    Q_INVOKABLE bool isDebugBuild() const;

signals:
    // A project made from an example is open; mesh is how its mesh is made ("blockMesh",
    // "snappyHexMesh", or "import", with exampleMeshImport)
    void exampleCreated(const QString &mesh);
    void projectNameChanged();
    void filePathChanged();
    void isModifiedChanged();
    void hasChangesSinceSaveChanged();
    void solverChanged();
    void projectOpened();
    void projectSaved();
    void geometryChanged();
    void cadChanged();
    // Meshing settings given by expressions of parameters took new values
    void meshSettingsFollowed();
    // Expressions or parameters changed other than through PhysicsSetup: an edited meshing
    // setting dropped its own, an undo, or the case's parameter file edited by hand
    void expressionsChanged();
    // A STEP file imported as the CAD item id (not one an example brings): MeshWorkflow
    // turns it if its program's up is not STORM's
    void cadImported(const QString &id);
    void suppressionChanged();
    void errorOccurred(const QString &message);
    void trashFailed(const QString &filePath);

private:
    bool createProject(const QString &parentDir, const QString &name, const QString &solver, int meshProcessors,
                       int solverProcessors, const QVariantMap &writeSettings, const QString &exampleFolder);
    QJsonObject toJson() const;
    bool        fromJson(const QJsonObject &obj);
    bool        writeToFile(const QString &path);
    void        markModified();
    // The document less its time of saving, to tell whether anything changed
    QJsonObject comparableDocument() const;
    static QStringList diskStateKeys();
    void        checkpoint();
    void        setChangedSinceSave(bool changed);
    // The expressions of meshing settings follow an edit of them
    void        followMeshSettings(const CaseModel &before);
    // commit: save the project and emit geometryChanged; a batch does that once after
    // cadHash's, by its files' paths, sizes, and times
    mutable QHash<QString, QString> m_cadHashes;
    bool        storeGeometry(const QString &sourcePath, bool commit = true);
    QString     geometryPath(const QString &relativePath) const;

    QString   m_projectName;
    QString   m_filePath;
    CaseModel m_case;
    QStringList m_pendingGeometry;  // imported before any project was open
    QStringList m_pendingCad;
    bool        storeCad(const QString &sourcePath);
    CadItem    *findCad(const QString &id);
    bool storeCadFiles(const CadItem &item, const QString &directory, QString *error);
    QString m_examplesRoot = QString::fromLatin1(":/storm/examples");
    QVariantMap m_exampleMeshImport;
    QJsonObject m_document;   // as last read: keeps entries this version doesn't know
    QDateTime m_createdAt;
    bool      m_modified = false;
    QJsonObject m_checkpoint;       // comparableDocument() at open, creation, or the user's save
    bool      m_changedSinceSave = false;
    History  *m_history = nullptr;
};

#endif // PROJECTMANAGER_H
