// FileAssociation: .storm files opened with STORM
#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QTemporaryDir>

#include "FileAssociation.h"

TEST(FileAssociationTest, TheSystemStartsTheAppImageTheLauncherOrTheProgram) {
  QTemporaryDir dir;
  const QString appImage = dir.filePath("STORM-0.1.3.AppImage");
  const QString launcher = dir.filePath("storm/AppRun");
  for (const QString &path : {appImage, launcher}) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  }
  QProcessEnvironment environment;
  EXPECT_EQ(FileAssociation::launcherFor(environment, "/opt/storm/appSTORM"), QStringLiteral("/opt/storm/appSTORM"));
  environment.insert("STORM_LAUNCHER", launcher);
  EXPECT_EQ(FileAssociation::launcherFor(environment, "/opt/storm/appSTORM"), launcher);
  environment.insert("APPIMAGE", appImage);
  EXPECT_EQ(FileAssociation::launcherFor(environment, "/opt/storm/appSTORM"), appImage);
  // One that is not there is not taken
  environment.insert("APPIMAGE", dir.filePath("gone.AppImage"));
  EXPECT_EQ(FileAssociation::launcherFor(environment, "/opt/storm/appSTORM"), launcher);
}

TEST(FileAssociationTest, TheMimeTypeAndDesktopEntryNameStormFiles) {
  EXPECT_TRUE(FileAssociation::mimeXml().contains(R"(<glob pattern="*.storm"/>)"));
  EXPECT_TRUE(FileAssociation::mimeXml().contains(R"(type="application/x-storm-project")"));
  const QString entry = FileAssociation::desktopEntry("/home/me/Apps/STORM.AppImage");
  EXPECT_TRUE(entry.contains("Exec=\"/home/me/Apps/STORM.AppImage\" %f\n"));
  EXPECT_TRUE(entry.contains("MimeType=application/x-storm-project;\n"));
  // The same type the packages carry
  QFile packaged(QStringLiteral(STORM_SOURCE_DIR "/linux_build/storm-project.xml"));
  ASSERT_TRUE(packaged.open(QIODevice::ReadOnly));
  EXPECT_EQ(QString::fromUtf8(packaged.readAll()), FileAssociation::mimeXml());
}

#ifdef Q_OS_LINUX
TEST(FileAssociationTest, RegisteringWritesTheTypeAndEntryAndFollowsAMovedLauncher) {
  QTemporaryDir data;
  FileAssociation association(data.path());
  // Not the user's own default applications
  association.setRunsTools(false);
  association.setLauncher("/opt/one/storm");
  EXPECT_TRUE(association.supported());
  EXPECT_FALSE(association.registered());
  // Not registered before: nothing to follow
  association.followLauncher();
  EXPECT_FALSE(QFile::exists(data.filePath("applications/storm.desktop")));

  ASSERT_TRUE(association.registerFileType());
  EXPECT_TRUE(association.registered());
  EXPECT_TRUE(QFile::exists(data.filePath("mime/packages/storm-project.xml")));
  QFile entry(data.filePath("applications/storm.desktop"));
  ASSERT_TRUE(entry.open(QIODevice::ReadOnly));
  EXPECT_TRUE(entry.readAll().contains("Exec=\"/opt/one/storm\" %f"));
  entry.close();

  // A new AppImage elsewhere
  association.setLauncher("/opt/two/storm");
  EXPECT_FALSE(association.registered());
  association.followLauncher();
  EXPECT_TRUE(association.registered());
}
#endif
