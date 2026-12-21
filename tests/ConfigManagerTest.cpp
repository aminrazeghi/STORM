#include "ConfigManager.h"
#include "FakeFoamInstall.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace {

void writeConfig(const QString &dirPath, const QByteArray &theme) {
  QDir().mkpath(dirPath);
  QFile file(dirPath + "/config.json");
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write("{\"theme\": \"" + theme + "\"}");
}

} // namespace

class ConfigManagerTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_configRoot.isValid());
    qputenv("XDG_CONFIG_HOME", m_configRoot.path().toLocal8Bit());
    ASSERT_TRUE(m_cacheRoot.isValid());
    qputenv("XDG_CACHE_HOME", m_cacheRoot.path().toLocal8Bit());
  }
  void TearDown() override {
    qunsetenv("XDG_CONFIG_HOME");
    qunsetenv("XDG_CACHE_HOME");
    qunsetenv("STORM_SHIPPED_OPENFOAM");
    if (m_previousHome.isEmpty())
      qunsetenv("HOME");
    else
      qputenv("HOME", m_previousHome);
  }

  // A home directory with these OpenFOAM installs, each holding etc/bashrc
  void useHomeWithInstalls(const QStringList &names) {
    ASSERT_TRUE(m_home.isValid());
    m_previousHome = qgetenv("HOME");
    qputenv("HOME", m_home.path().toLocal8Bit());
    for (const QString &name : names) {
      const QString etc = m_home.filePath("OpenFOAM/" + name + "/etc");
      QDir().mkpath(etc);
      QFile bashrc(etc + "/bashrc");
      ASSERT_TRUE(bashrc.open(QIODevice::WriteOnly));
    }
  }

  QTemporaryDir m_configRoot;
  QTemporaryDir m_cacheRoot;
  QTemporaryDir m_home;
  QByteArray m_previousHome;
};

TEST_F(ConfigManagerTest, ProjectsDirectoryDefaultsUnderHomeAndIsSaved) {
  useHomeWithInstalls({});
  ConfigManager config;
  EXPECT_EQ(config.projectsDirectory(), m_home.filePath("STORM-Projects"));
  EXPECT_FALSE(QDir(config.projectsDirectory()).exists());
  EXPECT_TRUE(config.ensureProjectsDirectory());
  EXPECT_TRUE(QDir(config.projectsDirectory()).exists());

  config.setProjectsDirectory(m_home.filePath("elsewhere/"));
  ConfigManager reopened;
  EXPECT_EQ(reopened.projectsDirectory(), m_home.filePath("elsewhere"));
  reopened.setProjectsDirectory("  ");
  EXPECT_EQ(reopened.projectsDirectory(), m_home.filePath("STORM-Projects"));
}

TEST_F(ConfigManagerTest, PreviousProjectsAreFoundOrRememberedNewestFirstWithTheirScreenshots) {
  useHomeWithInstalls({});
  ConfigManager config;
  const auto touch = [](const QString &path, qint64 secondsAgo) {
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("{}");
    file.setFileTime(QDateTime::currentDateTime().addSecs(-secondsAgo), QFileDevice::FileModificationTime);
  };
  EXPECT_TRUE(config.previousProjects().isEmpty());

  // Found in the folder, by the layout newProject makes; nothing else counts
  const QString found = config.projectsDirectory() + "/found/found.storm";
  touch(found, 100);
  touch(config.projectsDirectory() + "/other/different.storm", 50);
  // A project from before .storm, found by its .foam
  const QString older = config.projectsDirectory() + "/older/older.foam";
  touch(older, 200);
  // Remembered, from elsewhere, and newer
  const QString remembered = m_home.filePath("away/thing/thing.storm");
  touch(remembered, 10);
  touch(m_home.filePath("away/thing/preview.png"), 10);
  config.addRecentProject(remembered);
  const QString gone = m_home.filePath("away/gone.storm");
  config.addRecentProject(gone);

  const QVariantList projects = ConfigManager().previousProjects();
  ASSERT_EQ(projects.size(), 3);
  EXPECT_EQ(projects[2].toMap()["file"].toString(), older);
  EXPECT_EQ(projects[0].toMap()["file"].toString(), remembered);
  EXPECT_EQ(projects[0].toMap()["name"].toString(), QStringLiteral("thing"));
  EXPECT_TRUE(projects[0].toMap()["preview"].toString().endsWith("away/thing/preview.png"));
  EXPECT_TRUE(projects[0].toMap()["preview"].toString().startsWith("file:"));
  EXPECT_EQ(projects[1].toMap()["file"].toString(), found);
  EXPECT_TRUE(projects[1].toMap()["preview"].toString().isEmpty());
}

TEST_F(ConfigManagerTest, ProjectsSavedElsewhereAreRememberedInTheCacheAndAnOlderListCarriedOver) {
  useHomeWithInstalls({});
  const auto touch = [](const QString &path) {
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("{}");
  };
  // An older config held the list itself
  const QString older = m_home.filePath("old/place/place.storm");
  touch(older);
  QDir().mkpath(m_configRoot.filePath("STORM"));
  {
    QFile file(m_configRoot.filePath("STORM/config.json"));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("{\"recentProjects\": [\"" + older.toUtf8() + "\"]}");
  }
  ConfigManager config;
  EXPECT_EQ(config.recentProjectsFilePath(), m_cacheRoot.filePath("STORM/recent-projects.json"));
  EXPECT_TRUE(QFile::exists(config.recentProjectsFilePath()));

  const QString elsewhere = m_home.filePath("Desktop/wing/wing.storm");
  touch(elsewhere);
  config.addRecentProject(elsewhere);
  config.save();
  QFile saved(m_configRoot.filePath("STORM/config.json"));
  ASSERT_TRUE(saved.open(QIODevice::ReadOnly));
  EXPECT_FALSE(saved.readAll().contains("recentProjects"));

  // Another STORM's addition is kept when this one adds
  ConfigManager other;
  const QString third = m_home.filePath("third/third.storm");
  touch(third);
  other.addRecentProject(third);
  config.addRecentProject(elsewhere);

  QStringList files;
  for (const QVariant &project : ConfigManager().previousProjects())
    files << project.toMap()["file"].toString();
  EXPECT_TRUE(files.contains(older));
  EXPECT_TRUE(files.contains(elsewhere));
  EXPECT_TRUE(files.contains(third));
}

TEST_F(ConfigManagerTest, DetectsHomeInstallsNewestFirstWithEsiBeforeFoundation) {
  useHomeWithInstalls({"OpenFOAM-12", "OpenFOAM-v2306", "OpenFOAM-v2606", "ThirdParty-v2606"});

  ConfigManager config;

  QStringList home;
  for (const QString &path : config.openFoamPaths()) {
    if (path.startsWith(m_home.path()))
      home << QFileInfo(path).dir().absolutePath().section('/', -2, -2);
  }
  EXPECT_EQ(home, QStringList({"OpenFOAM-v2606", "OpenFOAM-v2306", "OpenFOAM-12"}));
}

TEST_F(ConfigManagerTest, SetterStoresBashrcWhenGivenInstallDirectory) {
  FakeFoamInstall install;
  install.addPrograms({"blockMesh", "snappyHexMesh", "surfaceFeatureExtract", "surfaceCheck", "surfaceTransformPoints", "surfacePatch", "surfaceClean", "surfaceSubset", "decomposePar", "reconstructParMesh", "checkMesh", "simpleFoam"});

  ConfigManager config;
  config.setOpenFoamPath(install.root());

  EXPECT_EQ(config.openFoamPath(), install.bashrc());
}

TEST_F(ConfigManagerTest, SetterRejectsUnsupportedInstallAndKeepsPath) {
  FakeFoamInstall install("12");
  ConfigManager config;
  const QString before = config.openFoamPath();
  QString failure;
  QObject::connect(&config, &ConfigManager::openFoamPathValidationFailed,
                   [&](const QString &error) { failure = error; });

  config.setOpenFoamPath(install.bashrc());

  EXPECT_EQ(config.openFoamPath(), before);
  EXPECT_TRUE(failure.startsWith("Unsupported OpenFOAM")) << failure.toStdString();
}

TEST_F(ConfigManagerTest, WithoutShippedOpenFoamTheInstalledOneIsUsed) {
  useHomeWithInstalls({"OpenFOAM-v2306"});
  ConfigManager config;

  EXPECT_TRUE(config.shippedOpenFoamPath().isEmpty());
  EXPECT_FALSE(config.useShippedOpenFoam());
  EXPECT_EQ(config.activeOpenFoamPath(), config.openFoamPath());
}

TEST_F(ConfigManagerTest, ShippedOpenFoamIsTheDefaultAndUserCanSwitchToInstalled) {
  useHomeWithInstalls({"OpenFOAM-v2306"});
  FakeFoamInstall shipped("v2606");
  QFile::remove(shipped.root() + "/META-INFO");
  QDir(shipped.root()).mkpath("META-INFO");
  QFile info(shipped.root() + "/META-INFO/api-info");
  ASSERT_TRUE(info.open(QIODevice::WriteOnly));
  info.write("api=2606\npatch=0\n");
  info.close();
  qputenv("STORM_SHIPPED_OPENFOAM", shipped.root().toLocal8Bit());

  ConfigManager config;
  const QString bashrc = QFileInfo(shipped.bashrc()).canonicalFilePath();
  EXPECT_TRUE(config.useShippedOpenFoam());
  EXPECT_EQ(config.activeOpenFoamPath(), bashrc);
  EXPECT_EQ(config.shippedOpenFoamVersion(), QStringLiteral("v2606"));

  int changes = 0;
  QObject::connect(&config, &ConfigManager::activeOpenFoamPathChanged, [&] { ++changes; });
  config.setUseShippedOpenFoam(false);
  EXPECT_EQ(changes, 1);
  EXPECT_FALSE(config.useShippedOpenFoam());
  EXPECT_EQ(config.activeOpenFoamPath(), config.openFoamPath());

  // The choice is kept; the shipped path is not, as an AppImage moves on each run
  ConfigManager reloaded;
  EXPECT_FALSE(reloaded.useShippedOpenFoam());
  QFile saved(m_configRoot.filePath("STORM/config.json"));
  ASSERT_TRUE(saved.open(QIODevice::ReadOnly));
  EXPECT_FALSE(saved.readAll().contains(shipped.root().toLocal8Bit()));
}

TEST_F(ConfigManagerTest, InstallInAPathWithSpacesIsRejected) {
  QTemporaryDir dir;
  const QString root = dir.filePath("with space");
  QDir().mkpath(root + "/etc");
  QFile bashrc(root + "/etc/bashrc");
  ASSERT_TRUE(bashrc.open(QIODevice::WriteOnly));
  bashrc.write("export WM_PROJECT_DIR=\"" + root.toLocal8Bit() + "\"\nexport WM_PROJECT_VERSION=v2306\n");
  bashrc.close();

  ConfigManager config;
  EXPECT_TRUE(config.validateOpenFoamPath(bashrc.fileName()).contains("contains spaces"));
}

TEST_F(ConfigManagerTest, DescribesInstallWithProgramPaths) {
  FakeFoamInstall install;
  install.addPrograms({"blockMesh", "snappyHexMesh", "surfaceFeatureExtract", "surfaceCheck", "surfaceTransformPoints", "surfacePatch", "surfaceClean", "surfaceSubset", "decomposePar", "reconstructParMesh", "checkMesh", "simpleFoam"});

  ConfigManager config;
  const QString description = config.describeOpenFoam(install.bashrc());

  EXPECT_TRUE(description.contains("OpenFOAM v2306")) << description.toStdString();
  EXPECT_TRUE(description.contains(install.root() + "/bin/snappyHexMesh"));
}

TEST_F(ConfigManagerTest, CfMeshIsAvailableOnlyWhereTheInstallationShipsCartesianMesh) {
  FakeFoamInstall install;
  install.addPrograms({"blockMesh", "snappyHexMesh", "surfaceFeatureExtract", "surfaceCheck", "surfaceTransformPoints", "surfacePatch", "surfaceClean", "surfaceSubset", "decomposePar", "reconstructParMesh", "checkMesh", "simpleFoam"});

  ConfigManager config;
  config.setOpenFoamPath(install.root());
  EXPECT_FALSE(config.cfMeshAvailable());

  // Built as a real installation is: its programs are under platforms/<build>/bin
  const QString bin = install.root() + "/platforms/linux64GccDPInt32Opt/bin";
  ASSERT_TRUE(QDir().mkpath(bin));
  QFile program(bin + "/cartesianMesh");
  ASSERT_TRUE(program.open(QIODevice::WriteOnly));
  program.write("#!/bin/sh\n");
  program.close();
  ASSERT_TRUE(QFile::setPermissions(program.fileName(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
  EXPECT_TRUE(config.cfMeshAvailable());
}
