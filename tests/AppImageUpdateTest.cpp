#include "AppImageUpdate.h"

#include "FakeFoamInstall.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace {

// What appimageupdatetool 2.0.0-alpha-1-20251018 printed updating 0.1.3 to 0.1.4 (-r), its
// progress lines started with an erase and a carriage return
const char *kRealOutput =
    "Checking for updates...\n"
    "zsync2: Using CA bundle found on system: /etc/ssl/certs/ca-certificates.crt\n"
    "... done!\n"
    "Starting update...\n\n"
    "Updating from generic server via ZSync\n"
    "zsync2: Target file: /apps/storm-0.1.4-x86_64.AppImage\n"
    "zsync2: Reading seed file: /apps/storm-0.1.3-x86_64.AppImage\n"
    "\x1b[2K\r29.9056% done (52.32 of 174.96 MiB)...\x1b[2K\r67.63% done (118.32 of 174.96 MiB)...\n"
    "zsync2: Usable data from seed files: 92.627983%\n"
    "zsync2: Fetching remaining blocks\n"
    "zsync2: Downloading from http://127.0.0.1:8765/storm-0.1.4-x86_64.AppImage\n"
    "zsync2: Verifying downloaded file\n"
    "\x1b[2K\r100.00% done (174.96 of 174.96 MiB)...\n"
    "zsync2: checksum matches OK\n"
    "Validation warning: AppImage not signed\n"
    "Removing old AppImage: /apps/storm-0.1.3-x86_64.AppImage\n"
    "Update successful. New file created: /apps/storm-0.1.4-x86_64.AppImage\n";

// A stand-in for appimageupdatetool: prints as it does, and writes and removes files as it
// does (-r: a new file of the release's name, the old one removed; -O: the file replaced, a
// .zs-old copy kept); FAKE_UPDATE_FAIL=1 leaves a .part file and fails
QString writeFakeTool(const QDir &dir) {
  const QString path = dir.filePath("appimageupdatetool");
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly))
    return {};
  file.write(R"SH(#!/bin/sh
mode="$1"; shift
info=""
if [ "$1" = "--update-info" ]; then info="$2"; shift 2; fi
old="$1"
dir="$(dirname "$old")"
echo "$mode|$info|$APPIMAGE_EXTRACT_AND_RUN|${APPIMAGE:-none}" > "$dir/tool-arguments"
if [ "$mode" = "--remove-old" ]; then target="$dir/storm-9.9.9-x86_64.AppImage"; else target="$old"; fi
echo "Checking for updates..."
echo "zsync2: Target file: $target"
echo "zsync2: Reading seed file: $old"
printf '\033[2K\r40.0%% done (1 of 2 MiB)...\n'
if [ "$FAKE_UPDATE_FAIL" = "1" ]; then
  echo partial > "$target.part"
  echo "zsync2: failed to retrieve from storm-9.9.9-x86_64.AppImage, status -1"
  echo "Update failed!"
  exit 1
fi
echo "zsync2: Fetching remaining blocks"
printf '\033[2K\r100.00%% done (2 of 2 MiB)...\n'
if [ "$mode" = "--remove-old" ]; then
  echo new > "$target"; rm -f "$old"
  echo "Update successful. New file created: $target"
else
  cp "$old" "$old.zs-old"; echo new > "$old"
  echo "Update successful. Updated existing file $old"
fi
)SH");
  file.close();
  file.setPermissions(file.permissions() | QFileDevice::ExeOwner);
  return path;
}

void writeFile(const QString &path, const QByteArray &contents) {
  QFile file(path);
  if (file.open(QIODevice::WriteOnly))
    file.write(contents);
}

QByteArray readFile(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

struct Result {
  bool done = false;
  bool succeeded = false;
  QString file;
  QString message;
  QList<double> fractions;
};

Result update(const QString &tool, const QString &appImage, const QString &information = {}) {
  AppImageUpdater updater;
  Result result;
  QObject::connect(&updater, &AppImageUpdater::progressChanged, [&](double fraction, const QString &) { result.fractions << fraction; });
  QObject::connect(&updater, &AppImageUpdater::finished, [&](bool succeeded, const QString &file, const QString &message) {
    result.done = true;
    result.succeeded = succeeded;
    result.file = file;
    result.message = message;
  });
  updater.start(tool, appImage, information);
  pumpUntil([&] { return result.done; }, 10000);
  return result;
}

} // namespace

TEST(AppImageUpdateTest, TheRealToolsOutputIsRead) {
  AppImageUpdate::Progress progress;
  QString pending;
  // In pieces, as a process delivers it, cut inside lines
  const QString text = QString::fromUtf8(kRealOutput);
  for (qsizetype at = 0; at < text.size(); at += 37)
    AppImageUpdate::readOutput(text.mid(at, 37), progress, pending);
  EXPECT_TRUE(progress.succeeded);
  EXPECT_FALSE(progress.failed);
  EXPECT_EQ(progress.target, QStringLiteral("/apps/storm-0.1.4-x86_64.AppImage"));
  EXPECT_DOUBLE_EQ(progress.fraction, 1.0);
  EXPECT_TRUE(progress.error.isEmpty()) << progress.error.toStdString();

  // A server without ranges: zsync's error, then the failure
  AppImageUpdate::Progress failure;
  pending.clear();
  AppImageUpdate::readOutput("zsync2: Fetching remaining blocks\n\x1b[2K\r68.09% done (119.14 of 174.96 MiB)...", failure, pending);
  EXPECT_EQ(failure.stage, QStringLiteral("Downloading what changed"));
  EXPECT_NEAR(failure.fraction, 0.6809, 1e-9);
  // As the tool prints it: its next message right after the progress line
  AppImageUpdate::readOutput("zsync_legacy: Other error? -1\nzsync2: failed to retrieve from storm-0.1.4-x86_64.AppImage, status -1\nUpdate failed!\n", failure, pending);
  EXPECT_TRUE(failure.failed);
  EXPECT_EQ(failure.error, QStringLiteral("failed to retrieve from storm-0.1.4-x86_64.AppImage, status -1"));
}

TEST(AppImageUpdateTest, AReleaseNamedFileTakesTheNewNameAndARenamedOneIsReplaced) {
  EXPECT_TRUE(AppImageUpdate::hasReleaseName("storm-0.1.4-x86_64.AppImage"));
  EXPECT_TRUE(AppImageUpdate::hasReleaseName("storm-0.2.0-rc1-x86_64.AppImage"));
  EXPECT_FALSE(AppImageUpdate::hasReleaseName("STORM.AppImage"));
  EXPECT_FALSE(AppImageUpdate::hasReleaseName("storm-x86_64.AppImage"));
  EXPECT_EQ(AppImageUpdate::toolArguments("/a/storm-0.1.4-x86_64.AppImage"),
            QStringList({"--remove-old", "/a/storm-0.1.4-x86_64.AppImage"}));
  EXPECT_EQ(AppImageUpdate::toolArguments("/a/STORM.AppImage", "zsync|http://h/s.zsync"),
            QStringList({"--overwrite", "--update-info", "zsync|http://h/s.zsync", "/a/STORM.AppImage"}));
  EXPECT_TRUE(AppImageUpdate::toolUrl().contains(AppImageUpdate::toolRelease()));
  EXPECT_EQ(AppImageUpdate::toolSha256().size(), 64);
}

TEST(AppImageUpdateTest, OnlyAnAppImageInAFolderItCanWriteCanUpdate) {
  QTemporaryDir dir;
  EXPECT_FALSE(AppImageUpdate::unavailableReason({}).isEmpty());
  EXPECT_FALSE(AppImageUpdate::unavailableReason(QDir(dir.path()).filePath("gone.AppImage")).isEmpty());
  const QString appImage = QDir(dir.path()).filePath("storm-0.1.4-x86_64.AppImage");
  writeFile(appImage, "old");
  EXPECT_TRUE(AppImageUpdate::unavailableReason(appImage).isEmpty());
  QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner);
  if (!QFileInfo(dir.path()).isWritable()) // root writes anywhere
    EXPECT_TRUE(AppImageUpdate::unavailableReason(appImage).contains("cannot be written"));
  QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

TEST(AppImageUpdateTest, TheToolIsTheOnePinnedOrNotRun) {
  QTemporaryDir dir;
  const QString path = QDir(dir.path()).filePath("tool");
  writeFile(path, "not the updater");
  EXPECT_FALSE(AppImageUpdate::toolIsValid(path));
  EXPECT_FALSE(AppImageUpdate::toolIsValid(QDir(dir.path()).filePath("missing")));
  EXPECT_TRUE(AppImageUpdate::toolCachePath().endsWith(QStringLiteral("appimageupdatetool-%1.AppImage").arg(AppImageUpdate::toolRelease())));
}

TEST(AppImageUpdateTest, AReleaseNamedAppImageIsUpdatedToANewFileAndTheOldOneGoes) {
  QTemporaryDir dir;
  const QDir root(dir.path());
  const QString tool = writeFakeTool(root);
  const QString appImage = root.filePath("storm-0.1.4-x86_64.AppImage");
  writeFile(appImage, "old");
  qputenv("APPIMAGE", appImage.toUtf8());
  const Result result = update(tool, appImage, "zsync|http://127.0.0.1/storm.zsync");
  qunsetenv("APPIMAGE");
  ASSERT_TRUE(result.done);
  EXPECT_TRUE(result.succeeded) << result.message.toStdString();
  EXPECT_EQ(result.file, root.filePath("storm-9.9.9-x86_64.AppImage"));
  EXPECT_EQ(readFile(result.file), "new\n");
  EXPECT_FALSE(QFile::exists(appImage));
  // Progress is reported (how often depends on how the output arrives)
  EXPECT_FALSE(result.fractions.isEmpty());
  // Without FUSE, given the test's update information, and without STORM's own AppImage variables
  EXPECT_EQ(readFile(root.filePath("tool-arguments")), "--remove-old|zsync|http://127.0.0.1/storm.zsync|1|none\n");
}

TEST(AppImageUpdateTest, ARenamedAppImageIsReplacedInPlaceWithoutItsOldCopy) {
  QTemporaryDir dir;
  const QDir root(dir.path());
  const QString tool = writeFakeTool(root);
  const QString appImage = root.filePath("STORM.AppImage");
  writeFile(appImage, "old");
  const Result result = update(tool, appImage);
  ASSERT_TRUE(result.done);
  EXPECT_TRUE(result.succeeded) << result.message.toStdString();
  EXPECT_EQ(result.file, appImage);
  EXPECT_EQ(readFile(appImage), "new\n");
  EXPECT_FALSE(QFile::exists(appImage + ".zs-old"));
}

TEST(AppImageUpdateTest, AFailedUpdateLeavesTheAppImageAndNoPartialFile) {
  QTemporaryDir dir;
  const QDir root(dir.path());
  const QString tool = writeFakeTool(root);
  const QString appImage = root.filePath("storm-0.1.4-x86_64.AppImage");
  writeFile(appImage, "old");
  qputenv("FAKE_UPDATE_FAIL", "1");
  const Result result = update(tool, appImage);
  qunsetenv("FAKE_UPDATE_FAIL");
  ASSERT_TRUE(result.done);
  EXPECT_FALSE(result.succeeded);
  EXPECT_TRUE(result.message.contains("failed to retrieve")) << result.message.toStdString();
  EXPECT_EQ(readFile(appImage), "old");
  EXPECT_FALSE(QFile::exists(root.filePath("storm-9.9.9-x86_64.AppImage.part")));

  // A file of the new name the user had already is theirs: a failure leaves it
  writeFile(root.filePath("storm-9.9.9-x86_64.AppImage"), "downloaded by hand");
  qputenv("FAKE_UPDATE_FAIL", "1");
  const Result again = update(tool, appImage);
  qunsetenv("FAKE_UPDATE_FAIL");
  EXPECT_FALSE(again.succeeded);
  EXPECT_EQ(readFile(root.filePath("storm-9.9.9-x86_64.AppImage")), "downloaded by hand");

  // A tool that cannot start
  const Result missing = update(root.filePath("no-such-tool"), appImage);
  ASSERT_TRUE(missing.done);
  EXPECT_FALSE(missing.succeeded);
  EXPECT_TRUE(missing.message.contains("could not start")) << missing.message.toStdString();
}
