#ifndef ANIMATIONFRAMES_H
#define ANIMATIONFRAMES_H

#include <QString>
#include <QStringList>

/**
 * AnimationFrames — the files an exported animation is made of, and the ffmpeg command
 * that makes a video of them: a folder of frame_0001.png, frame_0002.png, ... (one per
 * saved time, in order), then <name>.mp4 beside them where ffmpeg is found. Qt Core only.
 */
namespace AnimationFrames {

// frame_0001.png for index 0
QString frameName(int index);
// ffmpeg's input pattern for those names
QString framePattern();
// A folder for a new animation in the project's: <project>/animations/<field>-<n>, the
// first n not taken
QString newFolder(const QString &projectDirectory, const QString &name);
// ffmpeg found on PATH (or ffmpeg.exe), empty if none
QString ffmpeg();
// H.264 in an MP4 any player opens (yuv420p, even sides), at fps frames a second
QStringList ffmpegArguments(const QString &folder, double fps, const QString &output);

} // namespace AnimationFrames

#endif // !ANIMATIONFRAMES_H
