#include "ConfigManager.h"
#include "FakeFoamInstall.h"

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
  }
  void TearDown() override {
    qunsetenv("XDG_CONFIG_HOME");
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
  QTemporaryDir m_home;
  QByteArray m_previousHome;
};

TEST_F(ConfigManagerTest, MigratesLegacyStormConfig) {
  writeConfig(m_configRoot.path() + "/STORM", "nord");

  ConfigManager config;

  EXPECT_EQ(config.theme(), QStringLiteral("nord"));
  EXPECT_TRUE(QFile::exists(m_configRoot.path() + "/Ryujin/config.json"));
  EXPECT_TRUE(QFile::exists(m_configRoot.path() + "/STORM/config.json"));
}

TEST_F(ConfigManagerTest, ExistingConfigIsNotOverwrittenByLegacyConfig) {
  writeConfig(m_configRoot.path() + "/STORM", "nord");
  writeConfig(m_configRoot.path() + "/Ryujin", "dracula");

  ConfigManager config;

  EXPECT_EQ(config.theme(), QStringLiteral("dracula"));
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
  install.addPrograms({"blockMesh", "snappyHexMesh", "checkMesh", "simpleFoam"});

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

TEST_F(ConfigManagerTest, DescribesInstallWithProgramPaths) {
  FakeFoamInstall install;
  install.addPrograms({"blockMesh", "snappyHexMesh", "checkMesh", "simpleFoam"});

  ConfigManager config;
  const QString description = config.describeOpenFoam(install.bashrc());

  EXPECT_TRUE(description.contains("OpenFOAM v2306")) << description.toStdString();
  EXPECT_TRUE(description.contains(install.root() + "/bin/snappyHexMesh"));
}
