#include "ProjectManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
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
  EXPECT_EQ(m_manager.filePath(), project + "/cavity.foam");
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

TEST_F(ProjectManagerTest, NewProjectRefusesExistingDirectoryAndLeavesItAlone) {
  QDir(m_dir.path()).mkpath("cavity");
  writeFile(m_dir.filePath("cavity/cavity.foam"), "precious");

  EXPECT_FALSE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));

  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_FALSE(m_manager.hasProject());
  QFile file(m_dir.filePath("cavity/cavity.foam"));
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
  ASSERT_TRUE(reopened.openProject(m_dir.filePath("moved/cavity.foam")));

  EXPECT_EQ(reopened.caseDirectory(), m_dir.filePath("moved/case"));
  EXPECT_TRUE(reopened.hasCase());
}

TEST_F(ProjectManagerTest, SaveAsKeepsPointingAtSameCase) {
  ASSERT_TRUE(m_manager.newProject(m_dir.path(), "cavity", "simpleFoam"));
  const QString caseDir = m_manager.caseDirectory();
  QDir(m_dir.path()).mkpath("elsewhere/deep");

  ASSERT_TRUE(m_manager.saveProjectAs(m_dir.filePath("elsewhere/deep/copy.foam")));

  EXPECT_EQ(m_manager.caseDirectory(), caseDir);
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_dir.filePath("elsewhere/deep/copy.foam")));
  EXPECT_EQ(reopened.caseDirectory(), caseDir);
}

TEST_F(ProjectManagerTest, OlderProjectWithoutCaseOpensWithoutOne) {
  const QString path = m_dir.filePath("old.foam");
  writeFile(path, R"({"version": "1.0", "name": "old", "solver": "simpleFoam"})");

  ASSERT_TRUE(m_manager.openProject(path));

  EXPECT_TRUE(m_manager.caseDirectory().isEmpty());
  EXPECT_FALSE(m_manager.hasCase());
  EXPECT_TRUE(m_errors.isEmpty());
}

TEST_F(ProjectManagerTest, SavePreservesUnknownEntries) {
  const QString path = m_dir.filePath("p.foam");
  writeFile(path, R"({"name": "p", "solver": "simpleFoam", "futureSetting": {"a": 1}})");
  ASSERT_TRUE(m_manager.openProject(path));

  ASSERT_TRUE(m_manager.saveProject());

  EXPECT_EQ(readJson(path)["futureSetting"].toObject()["a"].toInt(), 1);
}

TEST_F(ProjectManagerTest, OpenReportsMalformedFile) {
  const QString path = m_dir.filePath("bad.foam");
  writeFile(path, "not json");

  EXPECT_FALSE(m_manager.openProject(path));
  EXPECT_EQ(m_errors.size(), 1);
}
