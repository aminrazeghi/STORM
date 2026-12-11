#include "AnimationFrames.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>

#include <gtest/gtest.h>

TEST(AnimationFramesTest, FramesAreNumberedAndFoldersNew) {
  EXPECT_EQ(AnimationFrames::frameName(0), "frame_0001.png");
  EXPECT_EQ(AnimationFrames::frameName(41), "frame_0042.png");
  QTemporaryDir project;
  const QString first = AnimationFrames::newFolder(project.path(), "alpha.water");
  EXPECT_EQ(first, project.filePath("animations/alpha.water-1"));
  ASSERT_TRUE(QDir().mkpath(first));
  EXPECT_EQ(AnimationFrames::newFolder(project.path(), "alpha.water"), project.filePath("animations/alpha.water-2"));
  // A name with what a folder should not hold
  EXPECT_EQ(AnimationFrames::newFolder(project.path(), "U x/y"), project.filePath("animations/U_x_y-1"));
}

// Real ffmpeg, where installed: three frames of odd sides make a video
TEST(AnimationFramesTest, FfmpegMakesAVideoOfTheFrames) {
  const QString ffmpeg = AnimationFrames::ffmpeg();
  if (ffmpeg.isEmpty())
    GTEST_SKIP() << "ffmpeg is not installed";
  QTemporaryDir folder;
  // 3 × 3 PPM frames would need conversion; ffmpeg makes the PNG frames itself
  for (int i = 0; i < 3; ++i) {
    QProcess make;
    make.start(ffmpeg, {"-y", "-f", "lavfi", "-i", QStringLiteral("color=c=blue:s=101x51"), "-frames:v", "1",
                        folder.filePath(AnimationFrames::frameName(i))});
    ASSERT_TRUE(make.waitForFinished(30000));
    ASSERT_EQ(make.exitCode(), 0) << make.readAllStandardError().toStdString();
  }
  QProcess encode;
  const QString output = folder.filePath("alpha.water.mp4");
  encode.start(ffmpeg, AnimationFrames::ffmpegArguments(folder.path(), 10, output));
  ASSERT_TRUE(encode.waitForFinished(60000));
  EXPECT_EQ(encode.exitCode(), 0) << encode.readAllStandardError().right(2000).toStdString();
  EXPECT_GT(QFileInfo(output).size(), 0);
}
