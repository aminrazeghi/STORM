#ifndef ANIMATIONEXPORT_H
#define ANIMATIONEXPORT_H

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QVariant>

/**
 * AnimationExport — Postprocessing's Export Animation (the QML singleton Animation): saves
 * each frame the view drew (qml/AnimationExportDialog.qml steps through the saved times
 * and grabs the view) with its time written in a corner, then makes them a video with
 * ffmpeg where it is found (AnimationFrames). Without ffmpeg the frames are the result.
 */
class AnimationExport : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool ffmpegFound READ ffmpegFound CONSTANT)
  Q_PROPERTY(bool encoding READ encoding NOTIFY encodingChanged)

public:
  explicit AnimationExport(QObject *parent = nullptr);
  ~AnimationExport() override;

  bool ffmpegFound() const { return !m_ffmpeg.isEmpty(); }
  bool encoding() const { return m_process && m_process->state() != QProcess::NotRunning; }

  // A new folder under the open project's animations/, named after what is shown
  Q_INVOKABLE QString newFolder(const QString &name) const;
  // The grabbed view (ItemGrabResult.image) as frame index in folder, label (the time) in
  // its bottom right corner; false if it could not be written
  Q_INVOKABLE bool saveFrame(const QVariant &image, const QString &folder, int index, const QString &label) const;
  // <folder>/<name>.mp4 from the folder's frames, at fps a second; encoded() says how it went
  Q_INVOKABLE void encode(const QString &folder, const QString &name, double fps);
  Q_INVOKABLE void cancel();

signals:
  void encodingChanged();
  // The video's path, or why there is none (the frames stay either way)
  void encoded(bool ok, const QString &path, const QString &message);

private:
  QString m_ffmpeg;
  QPointer<QProcess> m_process;
};

#endif // !ANIMATIONEXPORT_H
