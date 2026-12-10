#include "UpdateChecker.h"

#include "Logger.h"
#include "UpdateCheck.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

#ifndef STORM_VERSION
#define STORM_VERSION "unknown"
#endif

UpdateChecker::UpdateChecker(QObject *parent) : QObject(parent), m_network(new QNetworkAccessManager(this)) {}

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
