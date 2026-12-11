#include "AnimationFrames.h"

#include <QDir>
#include <QRegularExpression>
#include <QStandardPaths>

namespace AnimationFrames {

QString frameName(int index) { return QStringLiteral("frame_%1.png").arg(index + 1, 4, 10, QLatin1Char('0')); }

QString framePattern() { return QStringLiteral("frame_%04d.png"); }

QString newFolder(const QString &projectDirectory, const QString &name) {
  QString base = name;
  // A field such as alpha.water or a component: letters, digits, dots, and dashes only
  base.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]")), QStringLiteral("_"));
  if (base.isEmpty())
    base = QStringLiteral("animation");
  const QDir animations(QDir(projectDirectory).filePath(QStringLiteral("animations")));
  for (int n = 1;; ++n) {
    const QString folder = animations.filePath(QStringLiteral("%1-%2").arg(base).arg(n));
    if (!QDir(folder).exists())
      return folder;
  }
}

QString ffmpeg() { return QStandardPaths::findExecutable(QStringLiteral("ffmpeg")); }

QStringList ffmpegArguments(const QString &folder, double fps, const QString &output) {
  return {QStringLiteral("-y"),
          QStringLiteral("-framerate"),
          QString::number(fps),
          QStringLiteral("-i"),
          QDir(folder).filePath(framePattern()),
          // H.264 needs even sides
          QStringLiteral("-vf"),
          QStringLiteral("pad=ceil(iw/2)*2:ceil(ih/2)*2"),
          QStringLiteral("-c:v"),
          QStringLiteral("libx264"),
          QStringLiteral("-pix_fmt"),
          QStringLiteral("yuv420p"),
          output};
}

} // namespace AnimationFrames
