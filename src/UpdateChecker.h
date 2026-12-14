#ifndef UPDATECHECKER_H
#define UPDATECHECKER_H

#include <QObject>
#include <QPointer>
#include <QString>

#include "UpdateCheck.h"

class AppImageUpdater;
class InstallerDownload;
class QFile;
class QNetworkAccessManager;
class QNetworkReply;

/**
 * UpdateChecker — the QML singleton Updates: asks GitHub for the latest release of STORM's
 * repository (UpdateCheck::repository) and says whether it is newer than this build
 * (STORM_VERSION). One anonymous HTTPS request, with no details of the user or the project.
 * It also installs the release when asked (install): run as the Linux AppImage, AppImageUpdate's
 * tool, fetched once and checked (AppImageUpdate), downloads only what changed, and restart
 * starts the new file; installed on Windows by its installer, the release's installer is
 * downloaded and checked (InstallerUpdate), and restart runs it and quits, the installer
 * starting STORM again. Otherwise the title bar links to the release's page.
 */
class UpdateChecker : public QObject {
  Q_OBJECT
  // "idle", "checking", "upToDate", "available", or "failed"
  Q_PROPERTY(QString state READ state NOTIFY changed)
  Q_PROPERTY(bool available READ available NOTIFY changed)
  Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
  // The newest release's version ("0.1.5"), title, and page; empty until a check finds one
  Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY changed)
  Q_PROPERTY(QString releaseName READ releaseName NOTIFY changed)
  Q_PROPERTY(QString releaseUrl READ releaseUrl NOTIFY changed)
  // What the last check found, in a sentence
  Q_PROPERTY(QString message READ message NOTIFY changed)
  Q_PROPERTY(QString repository READ repository CONSTANT)
  // How this STORM updates itself: "appImage" (Linux) or "installer" (Windows)
  Q_PROPERTY(QString updateMethod READ updateMethod CONSTANT)
  // Whether the release found can be installed here, and why not
  Q_PROPERTY(bool canInstall READ canInstall NOTIFY changed)
  Q_PROPERTY(QString installUnavailableReason READ installUnavailableReason NOTIFY changed)
  // "idle", "preparing" (fetching the updater), "updating", "installed" (or, on Windows,
  // downloaded and ready to install), or "failed"
  Q_PROPERTY(QString installState READ installState NOTIFY installChanged)
  // 0 to 1, or -1 while unknown; the stage in words; what happened, in a sentence
  Q_PROPERTY(double installProgress READ installProgress NOTIFY installChanged)
  Q_PROPERTY(QString installStage READ installStage NOTIFY installChanged)
  Q_PROPERTY(QString installMessage READ installMessage NOTIFY installChanged)

public:
  explicit UpdateChecker(QObject *parent = nullptr);

  QString state() const { return m_state; }
  bool available() const { return m_state == QLatin1String("available"); }
  QString currentVersion() const;
  QString latestVersion() const { return m_latestVersion; }
  QString releaseName() const { return m_releaseName; }
  QString releaseUrl() const { return m_releaseUrl; }
  QString message() const { return m_message; }
  QString repository() const;
  QString updateMethod() const;
  bool canInstall() const;
  QString installUnavailableReason() const;
  QString installState() const { return m_installState; }
  double installProgress() const { return m_installProgress; }
  QString installStage() const { return m_installStage; }
  QString installMessage() const { return m_installMessage; }

  // Asks GitHub now; ignored while a check is under way. checked follows, with manual as
  // given, so a check asked for by hand can report its result and one at start stay quiet
  Q_INVOKABLE void check(bool manual = false);
  // Updates the AppImage, or downloads the installer, of the release found; ignored unless
  // canInstall and idle or failed
  Q_INVOKABLE void install();
  Q_INVOKABLE void cancelInstall();
  // Starts the updated AppImage, or the installer, which starts STORM again when it is done,
  // opening projectFile if given, and quits; false if it could not
  Q_INVOKABLE bool restart(const QString &projectFile = {});

signals:
  void changed();
  void checked(bool manual);
  void installChanged();

private:
  void finish(const QString &state, const QString &message, bool manual);
  // The AppImage this runs from ($APPIMAGE), or empty
  static QString appImage();
  void setInstall(const QString &state, double progress, const QString &stage, const QString &message = {});
  void runUpdater(const QString &tool);
  void downloadInstaller();
  bool runInstaller(const QString &projectFile);

  QNetworkAccessManager *m_network = nullptr;
  QString m_state = QStringLiteral("idle");
  QString m_latestVersion;
  QString m_releaseName;
  QString m_releaseUrl;
  QString m_message;
  UpdateCheck::Release m_release;
  AppImageUpdater *m_updater = nullptr;
  InstallerDownload *m_download = nullptr;
  QFile *m_toolDownload = nullptr;
  QPointer<QNetworkReply> m_toolReply;
  QString m_installState = QStringLiteral("idle");
  double m_installProgress = -1;
  QString m_installStage;
  QString m_installMessage;
  QString m_installedFile;
};

#endif // !UPDATECHECKER_H
