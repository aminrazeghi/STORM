#include "ProjectManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <gtest/gtest.h>

class ProjectManagerTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_dir.isValid());
    QObject::connect(&m_manager, &ProjectManager::errorOccurred,
                     [this](const QString &message) { m_errors << message; });
  }

  QJsonObject readJson(const QString &path) const {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
  }

  void writeFile(const QString &path, const QByteArray &contents) const {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(contents);
  }

  QTemporaryDir m_dir;
  ProjectManager m_manager;
  QStringList m_errors;
};

TEST_F(ProjectManagerTest, NewProjectCreatesMetadataAndCaseSeparately) {
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));

  const QString project = m_dir.filePath("cavity");
  EXPECT_EQ(m_manager.filePath(), project + "/cavity.storm");
  EXPECT_EQ(m_manager.caseDirectory(), project + "/case");
  EXPECT_TRUE(m_manager.hasCase());
  for (const char *name : {"0", "constant", "system", "logs"})
    EXPECT_TRUE(QFileInfo(project + "/case/" + name).isDir()) << name;
  EXPECT_TRUE(QFile::exists(project + "/case/case.foam"));
  EXPECT_EQ(QFileInfo(project + "/case/case.foam").size(), 0);

  const QJsonObject json = readJson(m_manager.filePath());
  EXPECT_EQ(json["caseDirectory"].toString(), QStringLiteral("case"));
  EXPECT_EQ(json["solver"].toString(), QStringLiteral("simpleFoam"));
}

// Only the write settings chosen are stored, and survive reopening; others stay defaults
TEST_F(ProjectManagerTest, ANewProjectKeepsTheWriteSettingsChosen) {
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "written", "", 1, 1,
                                   {{"writeFormat", "ascii"}, {"timePrecision", 8}, {"notASetting", 1}}));
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_manager.filePath()));
  const ValueStore &values = reopened.caseModel().setup.values;
  EXPECT_EQ(values.value("case/write/writeFormat").toString(), QStringLiteral("ascii"));
  EXPECT_EQ(values.value("case/write/timePrecision").toInt(), 8);
  EXPECT_FALSE(values.contains("case/write/notASetting"));
  EXPECT_FALSE(values.contains("case/write/writeCompression"));
}

TEST_F(ProjectManagerTest, ANewProjectRunsSeriallyOrOnTheProcessesChosen) {
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "serial", ""));
  EXPECT_EQ(m_manager.caseModel().snappy.processors, 1);
  EXPECT_FALSE(m_manager.caseModel().setup.values.contains("case/run/processors"));

  // Meshing's and the solver's, saved with the project
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "parallel", "", 3, 6));
  ASSERT_TRUE(m_manager.openProject(m_dir.filePath("parallel/parallel.storm")));
  EXPECT_EQ(m_manager.caseModel().snappy.processors, 3);
  EXPECT_EQ(m_manager.caseModel().setup.values.value("case/run/processors").toInt(), 6);
}

TEST_F(ProjectManagerTest, ImportedGeometryIsCopiedListedAndFoundOnReopen) {
  const QString source = m_dir.filePath("my part.v2.stl");
  writeFile(source, "solid");
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));

  ASSERT_TRUE(m_manager.addGeometry(source));

  const QString stored = m_dir.filePath("cavity/geometry/my part.v2.stl");
  EXPECT_TRUE(QFile::exists(stored));
  EXPECT_TRUE(QFile::exists(source));
  EXPECT_EQ(readJson(m_manager.filePath())["geometry"].toArray()[0].toString(),
            QStringLiteral("geometry/my part.v2.stl"));

  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_manager.filePath()));
  EXPECT_EQ(reopened.geometryFiles(), QStringList{stored});
}

TEST_F(ProjectManagerTest, ReimportReplacesCopyAndStoredFileIsNotCopiedOntoItself) {
  const QString source = m_dir.filePath("part.stl");
  writeFile(source, "one");
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));
  ASSERT_TRUE(m_manager.addGeometry(source));
  const QString stored = m_dir.filePath("cavity/geometry/part.stl");

  ASSERT_TRUE(m_manager.addGeometry(stored));
  QFile same(stored);
  ASSERT_TRUE(same.open(QIODevice::ReadOnly));
  EXPECT_EQ(same.readAll(), QByteArray("one"));
  same.close();

  writeFile(source, "two");
  ASSERT_TRUE(m_manager.addGeometry(source));
  ASSERT_TRUE(same.open(QIODevice::ReadOnly));
  EXPECT_EQ(same.readAll(), QByteArray("two"));
  EXPECT_EQ(m_manager.geometryFiles().size(), 1);
  EXPECT_FALSE(QFile::exists(stored + ".part"));
}

TEST_F(ProjectManagerTest, GeometryImportedBeforeProjectIsStoredOnNewProject) {
  const QString source = m_dir.filePath("part.stl");
  writeFile(source, "solid");
  ASSERT_TRUE(m_manager.addGeometry(source));
  EXPECT_TRUE(m_manager.geometryFiles().isEmpty());

  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));

  EXPECT_EQ(m_manager.geometryFiles(), QStringList{m_dir.filePath("cavity/geometry/part.stl")});
  EXPECT_FALSE(m_manager.isModified());
}

TEST_F(ProjectManagerTest, RemovedGeometryIsUnlistedButItsFileIsKept) {
  const QString source = m_dir.filePath("part.stl");
  writeFile(source, "solid");
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));
  ASSERT_TRUE(m_manager.addGeometry(source));

  m_manager.removeGeometry("part");

  EXPECT_TRUE(m_manager.geometryFiles().isEmpty());
  EXPECT_FALSE(readJson(m_manager.filePath()).contains("geometry"));
  EXPECT_TRUE(QFile::exists(m_dir.filePath("cavity/geometry/part.stl")));
}

TEST_F(ProjectManagerTest, MissingGeometryFileIsSkippedAndSaveAsKeepsReferences) {
  const QString source = m_dir.filePath("part.stl");
  writeFile(source, "solid");
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));
  ASSERT_TRUE(m_manager.addGeometry(source));
  const QString stored = m_dir.filePath("cavity/geometry/part.stl");

  QDir(m_dir.path()).mkpath("elsewhere");
  ASSERT_TRUE(m_manager.saveProjectAs(m_dir.filePath("elsewhere/copy.storm")));
  EXPECT_EQ(m_manager.geometryFiles(), QStringList{stored});

  QFile::remove(stored);
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_manager.filePath()));
  EXPECT_TRUE(reopened.geometryFiles().isEmpty());
  EXPECT_TRUE(m_errors.isEmpty());
}

TEST_F(ProjectManagerTest, NewProjectRefusesLocationOpenFoamCannotRead) {
  for (const QString &folder : {QStringLiteral("with space"), QStringLiteral("r\u00e9sum\u00e9")}) {
    QDir(m_dir.path()).mkpath(folder);
    EXPECT_FALSE(m_manager.newProject(m_dir.filePath(folder), "cavity", "simpleFoam")) << folder.toStdString();
    EXPECT_FALSE(QFileInfo::exists(m_dir.filePath(folder + "/cavity")));
  }
  EXPECT_EQ(m_errors.size(), 2);
}

TEST_F(ProjectManagerTest, NewProjectRefusesExistingDirectoryAndLeavesItAlone) {
  QDir(m_dir.path()).mkpath("cavity");
  writeFile(m_dir.filePath("cavity/cavity.storm"), "precious");

  EXPECT_FALSE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));

  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_FALSE(m_manager.hasProject());
  QFile file(m_dir.filePath("cavity/cavity.storm"));
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  EXPECT_EQ(file.readAll(), QByteArray("precious"));
}

TEST_F(ProjectManagerTest, NewProjectRejectsBadNames) {
  for (const char *name : {"", "  ", "../escape", "a/b", ".hidden", "has space"})
    EXPECT_FALSE(m_manager.newProject(m_dir.path(), name, "simpleFoam")) << name;
  EXPECT_FALSE(QFileInfo::exists(m_dir.filePath("../escape")));
}

TEST_F(ProjectManagerTest, NewProjectRejectsMissingParent) {
  EXPECT_FALSE(m_manager.newProject(m_dir.filePath("missing"), "cavity", "simpleFoam"));
  EXPECT_FALSE(m_manager.newProject(QString(), "cavity", "simpleFoam"));
}

TEST_F(ProjectManagerTest, FailedNewProjectKeepsOpenProject) {
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "first", "simpleFoam"));

  EXPECT_FALSE(m_manager.newProject(m_dir.path(), "first", "icoFoam"));

  EXPECT_EQ(m_manager.projectName(), QStringLiteral("first"));
  EXPECT_EQ(m_manager.solver(), QStringLiteral("simpleFoam"));
}

TEST_F(ProjectManagerTest, ProjectRoundTripsThroughFile) {
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));
  const QString path = m_manager.filePath();

  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(path));

  EXPECT_EQ(reopened.projectName(), QStringLiteral("cavity"));
  EXPECT_EQ(reopened.solver(), QStringLiteral("simpleFoam"));
  EXPECT_EQ(reopened.caseDirectory(), m_manager.caseDirectory());
  EXPECT_TRUE(reopened.hasCase());
}

TEST_F(ProjectManagerTest, MovedProjectFolderStillFindsCase) {
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));
  ASSERT_TRUE(QDir().rename(m_dir.filePath("cavity"), m_dir.filePath("moved")));

  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_dir.filePath("moved/cavity.storm")));

  EXPECT_EQ(reopened.caseDirectory(), m_dir.filePath("moved/case"));
  EXPECT_TRUE(reopened.hasCase());
}

TEST_F(ProjectManagerTest, SaveAsKeepsPointingAtSameCase) {
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));
  const QString caseDir = m_manager.caseDirectory();
  QDir(m_dir.path()).mkpath("elsewhere/deep");

  ASSERT_TRUE(m_manager.saveProjectAs(m_dir.filePath("elsewhere/deep/copy.storm")));

  EXPECT_EQ(m_manager.caseDirectory(), caseDir);
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_dir.filePath("elsewhere/deep/copy.storm")));
  EXPECT_EQ(reopened.caseDirectory(), caseDir);
}

TEST_F(ProjectManagerTest, OlderProjectWithoutCaseOpensWithoutOne) {
  const QString path = m_dir.filePath("old.storm");
  writeFile(path, R"({"version": "1.0", "name": "old", "solver": "simpleFoam"})");

  ASSERT_TRUE(m_manager.openProject(path));

  EXPECT_TRUE(m_manager.caseDirectory().isEmpty());
  EXPECT_FALSE(m_manager.hasCase());
  EXPECT_TRUE(m_errors.isEmpty());
}

TEST_F(ProjectManagerTest, SavePreservesUnknownEntries) {
  const QString path = m_dir.filePath("p.storm");
  writeFile(path, R"({"name": "p", "solver": "simpleFoam", "futureSetting": {"a": 1}})");
  ASSERT_TRUE(m_manager.openProject(path));

  ASSERT_TRUE(m_manager.saveProject());

  EXPECT_EQ(readJson(path)["futureSetting"].toObject()["a"].toInt(), 1);
}

TEST_F(ProjectManagerTest, OpenReportsMalformedFile) {
  const QString path = m_dir.filePath("bad.storm");
  writeFile(path, "not json");

  EXPECT_FALSE(m_manager.openProject(path));
  EXPECT_EQ(m_errors.size(), 1);
}

TEST_F(ProjectManagerTest, DeletingAProjectMovesItsOwnFolderToTheTrash) {
  // The Trash on the same disk as the project, inside the test's folder
  const QByteArray home = qgetenv("HOME");
  const QByteArray dataHome = qgetenv("XDG_DATA_HOME");
  qputenv("HOME", m_dir.path().toUtf8());
  qputenv("XDG_DATA_HOME", m_dir.filePath("data").toUtf8());
  // As ~/.local/share exists for a user: Qt makes only the Trash in it
  QDir().mkpath(m_dir.filePath("data"));
  QStringList trashFailures;
  QObject::connect(&m_manager, &ProjectManager::trashFailed, [&trashFailures](const QString &file) { trashFailures << file; });
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "old", ""));
  const QString old = m_manager.filePath();
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "current", ""));

  // The open project is not deleted under the user
  EXPECT_FALSE(m_manager.deleteProject(m_manager.filePath()));
  EXPECT_TRUE(QFile::exists(m_manager.filePath()));
  // Nor a project file whose folder is not its own
  writeFile(m_dir.filePath("loose.storm"), "{}");
  EXPECT_FALSE(m_manager.deleteProject(m_dir.filePath("loose.storm")));
  EXPECT_TRUE(QFile::exists(m_dir.filePath("loose.storm")));
  EXPECT_EQ(m_errors.size(), 2);

  EXPECT_TRUE(m_manager.deleteProject(old)) << m_errors.join('\n').toStdString();
  EXPECT_TRUE(trashFailures.isEmpty());
  EXPECT_FALSE(QFileInfo::exists(m_dir.filePath("old")));
  EXPECT_TRUE(QFileInfo::exists(m_dir.filePath("data/Trash/files/old/old.storm")));
  EXPECT_TRUE(QFile::exists(m_manager.filePath()));

  EXPECT_EQ(m_manager.folderUrl(old), QUrl::fromLocalFile(m_dir.filePath("old")));

  // Or for good, when the user agrees after the Trash failed
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "gone", ""));
  const QString gone = m_manager.filePath();
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "next", ""));
  EXPECT_TRUE(m_manager.deleteProject(gone, true));
  EXPECT_FALSE(QFileInfo::exists(m_dir.filePath("gone")));
  EXPECT_FALSE(QFileInfo::exists(m_dir.filePath("data/Trash/files/gone")));
  qputenv("HOME", home);
  if (dataHome.isNull())
    qunsetenv("XDG_DATA_HOME");
  else
    qputenv("XDG_DATA_HOME", dataHome);
}

TEST_F(ProjectManagerTest, AProjectFromBeforeStormIsRenamedAsItOpens) {
  QDir().mkpath(m_dir.filePath("old"));
  const QString older = m_dir.filePath("old/old.foam");
  writeFile(older, R"({"name": "old", "solver": "simpleFoam", "caseDirectory": "case"})");
  EXPECT_TRUE(ProjectManager::isProjectFileName(older));
  EXPECT_TRUE(ProjectManager::isProjectFileName("a/b.STORM"));
  EXPECT_FALSE(ProjectManager::isProjectFileName("a/b.stl"));

  ASSERT_TRUE(m_manager.openProject(older));
  EXPECT_EQ(m_manager.filePath(), m_dir.filePath("old/old.storm"));
  EXPECT_FALSE(QFile::exists(older));
  EXPECT_EQ(readJson(m_manager.filePath())["name"].toString(), QStringLiteral("old"));

  // One that has a .storm beside it already is opened as it is
  QDir().mkpath(m_dir.filePath("both"));
  writeFile(m_dir.filePath("both/both.foam"), R"({"name": "both", "solver": ""})");
  writeFile(m_dir.filePath("both/both.storm"), R"({"name": "both", "solver": ""})");
  ASSERT_TRUE(m_manager.openProject(m_dir.filePath("both/both.foam")));
  EXPECT_EQ(m_manager.filePath(), m_dir.filePath("both/both.foam"));
  EXPECT_TRUE(QFile::exists(m_dir.filePath("both/both.foam")));
}

TEST_F(ProjectManagerTest, SaveAsAlwaysWritesAStormFile) {
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));
  ASSERT_TRUE(m_manager.saveProjectAs(m_dir.filePath("copy")));
  EXPECT_EQ(m_manager.filePath(), m_dir.filePath("copy.storm"));
  EXPECT_TRUE(QFile::exists(m_dir.filePath("copy.storm")));
  ASSERT_TRUE(m_manager.saveProjectAs(m_dir.filePath("again.foam")));
  EXPECT_EQ(m_manager.filePath(), m_dir.filePath("again.foam.storm"));
}

// Most edits are saved at once, so closing compares with the project as opened or as the
// user last saved it: Don't Save puts that back, less what follows the files on disk
TEST_F(ProjectManagerTest, ChangesSinceTheUsersSaveAreAskedAboutAndCanBeTakenBack) {
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "wing", "simpleFoam"));
  EXPECT_FALSE(m_manager.hasChangesSinceSave());

  // An edit saved at once is still a change since the user's save
  BlockMeshSettings block = m_manager.caseModel().blockMesh;
  block.hasDomain = true;
  block.max = {1, 1, 1};
  block.cells = {30, 20, 20};
  m_manager.setBlockMesh(block);
  ASSERT_TRUE(m_manager.saveProject());
  EXPECT_FALSE(m_manager.isModified());
  EXPECT_TRUE(m_manager.hasChangesSinceSave());

  // The user's Save makes it the state to come back to
  ASSERT_TRUE(m_manager.saveChanges());
  EXPECT_FALSE(m_manager.hasChangesSinceSave());

  // A case written or a mesh made since is not a change Don't Save takes back
  m_manager.recordGeneratedFile("system/blockMeshDict", "abc");
  m_manager.setMeshMethod("blockMesh");
  ASSERT_TRUE(m_manager.saveProject());
  EXPECT_FALSE(m_manager.hasChangesSinceSave());

  block.cells = {40, 20, 20};
  m_manager.setBlockMesh(block);
  ASSERT_TRUE(m_manager.saveProject());
  EXPECT_TRUE(m_manager.hasChangesSinceSave());
  EXPECT_EQ(readJson(m_manager.filePath())["blockMesh"].toObject()["cells"].toArray().first().toInt(), 40);

  ASSERT_TRUE(m_manager.discardChanges());
  EXPECT_FALSE(m_manager.hasChangesSinceSave());
  EXPECT_EQ(m_manager.caseModel().blockMesh.cells[0], 30);
  const QJsonObject saved = readJson(m_manager.filePath());
  EXPECT_EQ(saved["blockMesh"].toObject()["cells"].toArray().first().toInt(), 30);
  EXPECT_EQ(saved["meshMethod"].toString(), QStringLiteral("blockMesh"));
  EXPECT_EQ(saved["generatedFiles"].toObject()["system/blockMeshDict"].toString(), QStringLiteral("abc"));

  // Reopened, nothing has changed yet
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_manager.filePath()));
  EXPECT_FALSE(reopened.hasChangesSinceSave());
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
}
