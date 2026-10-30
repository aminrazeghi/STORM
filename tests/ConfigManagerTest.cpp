#include "ConfigManager.h"

#include <QDir>
#include <QFile>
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
  void TearDown() override { qunsetenv("XDG_CONFIG_HOME"); }

  QTemporaryDir m_configRoot;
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
