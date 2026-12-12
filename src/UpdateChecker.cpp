#include "UpdateChecker.h"

#include "AppImageUpdate.h"
#include "Logger.h"
#include "TerminalLauncher.h"
#include "UpdateCheck.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

#ifndef STORM_VERSION
#define STORM_VERSION "unknown"
#endif

UpdateChecker::UpdateChecker(QObject *parent)
    : QObject(parent), m_network(new QNetworkAccessManager(this)), m_updater(new AppImageUpdater(this)) {
  connect(m_updater, &AppImageUpdater::progressChanged, this, [this](double fraction, const QString &stage) {
    setInstall(QStringLiteral("updating"), fraction, stage);
  });
  connect(m_updater, &AppImageUpdater::finished, this, [this](bool succeeded, const QString &file, const QString &message) {
    if (succeeded) {
      m_installedFile = file;
      setInstall(QStringLiteral("installed"), 1, {}, tr("STORM %1 is installed (%2). Restart to use it.").arg(m_latestVersion, file));
    } else {
      setInstall(QStringLiteral("failed"), -1, {}, message);
    }
    Logger::info(m_installMessage);
  });
}

QString UpdateChecker::currentVersion() const { return QStringLiteral(STORM_VERSION); }

QString UpdateChecker::repository() const { return UpdateCheck::repository(); }

void UpdateChecker::check(bool manual) {
  if (m_state == QLatin1String("checking"))
    return;
  m_state = QStringLiteral("checking");
  emit changed();
  QNetworkRequest request{QUrl(UpdateCheck::latestReleaseApi())};
  // GitHub's API asks for a User-Agent: the program's, nothing of the user's
  request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("STORM/%1").arg(currentVersion()));
  request.setRawHeader("Accept", "application/vnd.github+json");
  request.setTransferTimeout(15000);
  QNetworkReply *reply = m_network->get(request);
  connect(reply, &QNetworkReply::finished, this, [this, reply, manual] {
    reply->deleteLater();
    const QByteArray body = reply->readAll();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() != QNetworkReply::NoError && body.isEmpty()) {
      finish(QStringLiteral("failed"), tr("Could not reach GitHub to check for updates: %1").arg(reply->errorString()), manual);
      return;
    }
    const UpdateCheck::Release release = UpdateCheck::parseLatestRelease(body);
    if (!release.error.isEmpty()) {
      finish(QStringLiteral("failed"),
             status == 404 ? tr("%1 has no published release yet.").arg(repository())
                           : tr("Could not check for updates: %1").arg(release.error),
             manual);
      return;
    }
    m_latestVersion = release.version;
    m_releaseName = release.name;
    m_releaseUrl = release.url.isEmpty() ? UpdateCheck::releasesPage() : release.url;
    if (UpdateCheck::compareVersions(release.version, currentVersion()) > 0)
      finish(QStringLiteral("available"), tr("STORM %1 is available; this is %2.").arg(release.version, currentVersion()), manual);
    else
      finish(QStringLiteral("upToDate"), tr("STORM %1 is the latest release.").arg(currentVersion()), manual);
  });
}

void UpdateChecker::finish(const QString &state, const QString &message, bool manual) {
  m_state = state;
  m_message = message;
  emit changed();
  // A check at start is quiet unless it finds something; one asked for always says
  if (manual || state == QLatin1String("available"))
    Logger::info(message);
  emit checked(manual);
}

QString UpdateChecker::appImage() { return qEnvironmentVariable("APPIMAGE"); }

QString UpdateChecker::installUnavailableReason() const { return AppImageUpdate::unavailableReason(appImage()); }

bool UpdateChecker::canInstall() const { return available() && installUnavailableReason().isEmpty(); }

void UpdateChecker::setInstall(const QString &state, double progress, const QString &stage, const QString &message) {
  m_installState = state;
  m_installProgress = progress;
  m_installStage = stage;
  if (!message.isEmpty() || state == QLatin1String("preparing"))
    m_installMessage = message;
  emit installChanged();
}

void UpdateChecker::install() {
  if (!canInstall() || (m_installState != QLatin1String("idle") && m_installState != QLatin1String("failed")))
    return;
  Logger::info(tr("Updating %1 to STORM %2").arg(appImage(), m_latestVersion));
  const QString tool = AppImageUpdate::toolCachePath();
  if (AppImageUpdate::toolIsValid(tool)) {
    runUpdater(tool);
    return;
  }
  // The updater, once: AppImageUpdate's pinned release, checked by its SHA-256 before it runs
  setInstall(QStringLiteral("preparing"), -1, tr("Fetching the updater (AppImageUpdate %1)").arg(AppImageUpdate::toolRelease()));
  QDir().mkpath(QFileInfo(tool).absolutePath());
  m_toolDownload = new QFile(tool + QStringLiteral(".part"), this);
  if (!m_toolDownload->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    setInstall(QStringLiteral("failed"), -1, {}, tr("Could not write the updater to %1: %2").arg(m_toolDownload->fileName(), m_toolDownload->errorString()));
    m_toolDownload->deleteLater();
    m_toolDownload = nullptr;
    return;
  }
  QNetworkRequest request{QUrl(AppImageUpdate::toolUrl())};
  request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("STORM/%1").arg(currentVersion()));
  request.setTransferTimeout(30000);
  QNetworkReply *reply = m_network->get(request);
  m_toolReply = reply;
  connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
    if (m_toolDownload)
      m_toolDownload->write(reply->readAll());
  });
  connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
    if (m_installState == QLatin1String("preparing"))
      setInstall(m_installState, total > 0 ? double(received) / double(total) : -1, m_installStage);
  });
  connect(reply, &QNetworkReply::finished, this, [this, reply, tool] {
    reply->deleteLater();
    QFile *file = m_toolDownload;
    m_toolDownload = nullptr;
    if (!file)
      return;
    file->write(reply->readAll());
    file->close();
    const QString part = file->fileName();
    file->deleteLater();
    if (m_installState != QLatin1String("preparing")) { // cancelled meanwhile
      QFile::remove(part);
      return;
    }
    if (reply->error() != QNetworkReply::NoError) {
      QFile::remove(part);
      setInstall(QStringLiteral("failed"), -1, {}, tr("Could not download the updater: %1").arg(reply->errorString()));
      return;
    }
    if (!AppImageUpdate::toolIsValid(part)) {
      QFile::remove(part);
      setInstall(QStringLiteral("failed"), -1, {},
                 tr("The updater downloaded from %1 is not the one STORM expects (its checksum differs), so it was not run.")
                     .arg(AppImageUpdate::toolUrl()));
      return;
    }
    QFile::remove(tool);
    if (!QFile::rename(part, tool)) {
      QFile::remove(part);
      setInstall(QStringLiteral("failed"), -1, {}, tr("Could not keep the updater in %1.").arg(tool));
      return;
    }
    QFile::setPermissions(tool, QFile::permissions(tool) | QFileDevice::ExeOwner | QFileDevice::ReadOwner);
    runUpdater(tool);
  });
}

void UpdateChecker::runUpdater(const QString &tool) {
  setInstall(QStringLiteral("updating"), -1, tr("Starting the update"));
  // A test points it elsewhere (zsync|<url of a .zsync>); otherwise the AppImage's own
  m_updater->start(tool, appImage(), qEnvironmentVariable("STORM_UPDATE_INFORMATION"));
}

void UpdateChecker::cancelInstall() {
  if (m_installState == QLatin1String("preparing")) {
    setInstall(QStringLiteral("failed"), -1, {}, tr("The update was stopped; this version is unchanged."));
    if (m_toolReply)
      m_toolReply->abort();
  } else if (m_installState == QLatin1String("updating")) {
    m_updater->cancel();
  }
}

bool UpdateChecker::restart(const QString &projectFile) {
  if (m_installState != QLatin1String("installed") || !QFileInfo(m_installedFile).isFile())
    return false;
  QStringList arguments;
  if (!projectFile.isEmpty())
    arguments << projectFile;
  if (!TerminalLauncher::startDetached(m_installedFile, arguments, QDir::currentPath())) {
    setInstall(m_installState, 1, {}, tr("Could not start %1; start it yourself to use the new version.").arg(m_installedFile));
    return false;
  }
  Logger::info(tr("Restarting as %1").arg(m_installedFile));
  QTimer::singleShot(0, qApp, &QCoreApplication::quit);
  return true;
}
