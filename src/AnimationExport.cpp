#include "AnimationExport.h"

#include "AnimationFrames.h"
#include "Logger.h"
#include "ProjectManager.h"

#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QImage>
#include <QPainter>
#include <QPainterPath>

AnimationExport::AnimationExport(QObject *parent) : QObject(parent), m_ffmpeg(AnimationFrames::ffmpeg()) {}

AnimationExport::~AnimationExport() { cancel(); }

QString AnimationExport::newFolder(const QString &name) const {
  return AnimationFrames::newFolder(ProjectManager::instance().projectDirectory(), name);
}

bool AnimationExport::saveFrame(const QVariant &image, const QString &folder, int index, const QString &label) const {
  QImage frame = image.value<QImage>();
  if (frame.isNull() || !QDir().mkpath(folder))
    return false;
  frame = frame.convertToFormat(QImage::Format_RGB32);
  if (!label.isEmpty()) {
    QPainter painter(&frame);
    painter.setRenderHint(QPainter::Antialiasing);
    QFont font = painter.font();
    font.setPixelSize(std::max(14, frame.height() / 28));
    font.setBold(true);
    // Light text with a dark edge, legible on any colour of the view
    QPainterPath path;
    const QFontMetrics metrics(font);
    const int margin = font.pixelSize();
    path.addText(frame.width() - margin - metrics.horizontalAdvance(label), frame.height() - margin, font, label);
    painter.setPen(QPen(QColor(20, 24, 30, 220), std::max(2, font.pixelSize() / 6), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(path);
    painter.fillPath(path, QColor(245, 247, 250));
  }
  return frame.save(QDir(folder).filePath(AnimationFrames::frameName(index)));
}

void AnimationExport::encode(const QString &folder, const QString &name, double fps) {
  if (m_ffmpeg.isEmpty()) {
    emit encoded(false, {}, tr("ffmpeg was not found, so the frames are the animation: %1").arg(folder));
    return;
  }
  cancel();
  const QString output = QDir(folder).filePath(name + QStringLiteral(".mp4"));
  auto *process = new QProcess(this);
  m_process = process;
  process->setProcessChannelMode(QProcess::MergedChannels);
  connect(process, &QProcess::finished, this, [this, process, output, folder](int exitCode, QProcess::ExitStatus status) {
    const QString said = QString::fromLocal8Bit(process->readAll()).trimmed().section(QLatin1Char('\n'), -1);
    process->deleteLater();
    emit encodingChanged();
    if (status == QProcess::NormalExit && exitCode == 0 && QFileInfo(output).size() > 0) {
      Logger::info(QStringLiteral("Animation written: %1").arg(output));
      emit encoded(true, output, {});
    } else {
      emit encoded(false, {}, tr("ffmpeg could not make the video (%1); the frames are in %2").arg(said, folder));
    }
  });
  connect(process, &QProcess::errorOccurred, this, [this, process, folder](QProcess::ProcessError error) {
    if (error != QProcess::FailedToStart)
      return;
    process->deleteLater();
    emit encodingChanged();
    emit encoded(false, {}, tr("ffmpeg could not start; the frames are in %1").arg(folder));
  });
  process->start(m_ffmpeg, AnimationFrames::ffmpegArguments(folder, fps, output));
  emit encodingChanged();
}

void AnimationExport::cancel() {
  if (m_process && m_process->state() != QProcess::NotRunning) {
    m_process->disconnect(this);
    m_process->kill();
    m_process->waitForFinished(2000);
    m_process->deleteLater();
    emit encodingChanged();
  }
}
