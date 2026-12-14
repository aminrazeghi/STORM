#ifndef INSTALLERUPDATE_H
#define INSTALLERUPDATE_H

#include <QByteArray>
#include <QCryptographicHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>

class QFile;
class QNetworkAccessManager;
class QNetworkReply;

/**
 * InstallerUpdate — updating a STORM that its Windows installer (packaging/windows/storm.iss,
 * Inno Setup) installed. The release's installer is downloaded whole into the cache and checked
 * against the release's SHA256SUMS-windows.txt (InstallerDownload); restarting runs it silently
 * over the installation (the same folder and install mode as before, Inno Setup's
 * UsePreviousAppDir and UsePreviousPrivileges) and quits, and the installer starts STORM again
 * with the project that was open (/RELAUNCH=yes, /OPEN=<project>, read by storm.iss). Qt Core
 * and Qt Network; nothing here depends on running on Windows, so it is tested on Linux too.
 */
namespace InstallerUpdate {

// The release's installer for a version (storm-<version>-windows-x86_64-setup.exe), as
// package-windows.ps1 names it, and the file of its checksums, as the workflow names it
QString installerName(const QString &version);
QString checksumsName();
// The SHA-256 a checksums file (sha256sum's "<hex>  <name>", or "<hex> *<name>") gives for
// fileName, in lower-case hex; empty if it lists none
QByteArray checksumFor(const QByteArray &sums, const QString &fileName);
// A file's SHA-256 in lower-case hex; empty if it cannot be read
QByteArray fileSha256(const QString &path);

// Whether the STORM in appDir was installed by its installer: Inno Setup puts its uninstaller,
// unins000.exe, beside the program
bool isInstalled(const QString &appDir);
// Why the STORM in appDir cannot update itself, in a sentence; empty if it can
QString unavailableReason(const QString &appDir);

// Where installers are downloaded: the cache's updates/
QString downloadDirectory();
// Removes what earlier updates left in dir: installers (and partial ones) of versions up to
// currentVersion, and the logs of older versions (the last update's stays, for a look)
void removeOldDownloads(const QString &dir, const QString &currentVersion);
// The installer's arguments: no questions, its progress shown, STORM closed if still running,
// no restart of Windows, a log, and STORM started again after with projectFile, if any
QStringList installerArguments(const QString &logFile, const QString &projectFile);

} // namespace InstallerUpdate

// Downloads a release's installer and checks it: first the checksums file, then the installer
// into <target>.part, hashed as it arrives, renamed to target only if its SHA-256 is the one
// listed. An installer already at target with that SHA-256 is not downloaded again.
class InstallerDownload : public QObject {
  Q_OBJECT

public:
  explicit InstallerDownload(QObject *parent = nullptr);
  ~InstallerDownload() override;

  // Ignored while a download runs
  void start(const QString &installerUrl, const QString &checksumsUrl, const QString &target, const QString &userAgent);
  void cancel();
  bool running() const { return !m_target.isEmpty(); }

signals:
  // 0 to 1, or -1 while unknown
  void progressChanged(double fraction, const QString &stage);
  // The installer on success; else why it failed
  void finished(bool succeeded, const QString &file, const QString &message);

private:
  QNetworkReply *get(const QString &url);
  void checksumsReceived(QNetworkReply *reply);
  void installerReceived(QNetworkReply *reply);
  void fail(const QString &message);

  QNetworkAccessManager *m_network = nullptr;
  QPointer<QNetworkReply> m_reply;
  QFile *m_part = nullptr;
  QCryptographicHash m_hash{QCryptographicHash::Sha256};
  QString m_installerUrl;
  QString m_target;
  QString m_userAgent;
  QByteArray m_expected;
  bool m_cancelled = false;
  bool m_writeFailed = false;
};

#endif // !INSTALLERUPDATE_H
