#ifndef APPIMAGEUPDATE_H
#define APPIMAGEUPDATE_H

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

/**
 * AppImageUpdate — updating the AppImage STORM runs from, Qt Core only. The AppImage carries
 * its update information (package-linux.sh: gh-releases-zsync, the release's .zsync file), and
 * AppImageUpdate's appimageupdatetool, a pinned release fetched once into the cache and checked
 * by its SHA-256 (UpdateChecker downloads it), reads it: zsync takes from the AppImage on disk
 * every block the new one shares with it and downloads the rest, about a tenth of the file
 * between 0.1.3 and 0.1.4. Where the file has a release's name (storm-0.1.4-x86_64.AppImage),
 * the new one takes its own (-r: the old one goes); where the user renamed it, a launcher may
 * point at it, so it is replaced in place (-O) and its .zs-old copy removed.
 */
namespace AppImageUpdate {

// The pinned release of AppImageUpdate whose appimageupdatetool runs the update
QString toolRelease();
QString toolUrl();
// Its SHA-256, in hex
QByteArray toolSha256();
// Whether the file at path is that tool
bool toolIsValid(const QString &path);
// Where it is kept: the cache, by its release
QString toolCachePath();

// Whether a file name is a release's own (storm-<version>-x86_64.AppImage)
bool hasReleaseName(const QString &fileName);
// The tool's arguments to update appImage: -r or -O as above, the update information given
// (a test's: zsync|<url>) or the AppImage's own, and the file
QStringList toolArguments(const QString &appImage, const QString &updateInformation = {});

// Why appImage cannot be updated where it is, in a sentence; empty if it can. An empty path is
// a STORM that is not an AppImage (a developer build, the tar bundle, a distribution package)
QString unavailableReason(const QString &appImage);

// What the tool's output says so far, read as it comes
struct Progress {
  // 0 to 1 within the current stage, or -1 while unknown
  double fraction = -1;
  // In words: checking, reading the current file, downloading, verifying
  QString stage;
  // The file being written, then the updated file
  QString target;
  bool succeeded = false;
  bool failed = false;
  // The last error the tool reported
  QString error;
};
// Reads one more piece of the tool's output; lines end in \n or \r (its progress line)
void readOutput(const QString &text, Progress &progress, QString &pending);

} // namespace AppImageUpdate

// Runs appimageupdatetool on an AppImage, with the AppImage's own variables left out of its
// environment, and without FUSE (APPIMAGE_EXTRACT_AND_RUN). Leftovers are removed: the partial
// file of a failed update, and the .zs-old copy a replacement in place keeps.
class AppImageUpdater : public QObject {
  Q_OBJECT

public:
  explicit AppImageUpdater(QObject *parent = nullptr);

  // Ignored while an update runs
  void start(const QString &tool, const QString &appImage, const QString &updateInformation = {});
  void cancel();
  bool running() const;

signals:
  void progressChanged(double fraction, const QString &stage);
  // The updated file on success; else why it failed
  void finished(bool succeeded, const QString &file, const QString &message);

private:
  void finish(int exitCode, QProcess::ExitStatus status);

  QProcess *m_process = nullptr;
  QString m_appImage;
  QString m_pending;
  AppImageUpdate::Progress m_progress;
  bool m_cancelled = false;
  // Whether the file it writes was there before it (then a failure leaves it alone)
  bool m_targetExisted = true;
};

#endif // !APPIMAGEUPDATE_H
