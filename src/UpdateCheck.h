#ifndef UPDATECHECK_H
#define UPDATECHECK_H

#include <QByteArray>
#include <QList>
#include <QString>

/**
 * UpdateCheck — what a check for a newer STORM needs, Qt Core only: the GitHub repository
 * whose releases are STORM's (STORM_GITHUB_REPOSITORY, a CMake cache variable, "owner/name"),
 * reading the API's latest release, and comparing versions. UpdateChecker does the request.
 */
namespace UpdateCheck {

// "aminrazeghi/STORM" unless configured otherwise (-DSTORM_GITHUB_REPOSITORY=owner/name)
QString repository();
// https://api.github.com/repos/<repository>/releases/latest: the newest release that is
// neither a draft nor a prerelease
QString latestReleaseApi(const QString &ownerAndName = repository());
// https://github.com/<repository>/releases, for when the release has no page of its own
QString releasesPage(const QString &ownerAndName = repository());

// A file of a release: its name, where to download it, and its size in bytes
struct Asset {
  QString name;
  QString url;
  qint64 size = 0;
};

struct Release {
  // Its version without a leading v ("0.1.5" for tag v0.1.5), its title, and its page
  QString version;
  QString name;
  QString url;
  // Its files (the packages, the checksums)
  QList<Asset> assets;
  // Why the reply could not be read; empty if it was
  QString error;
};
// The API's reply for the latest release
Release parseLatestRelease(const QByteArray &json);
// The asset of that name, or null
const Asset *findAsset(const Release &release, const QString &name);

// -1, 0, or 1 as a is older than, the same as, or newer than b. Dotted numbers compared one
// by one (0.1.10 after 0.1.9; a missing part is 0), a leading v ignored, and a version with a
// suffix (0.2.0-rc1) before the same without one
int compareVersions(const QString &a, const QString &b);

} // namespace UpdateCheck

#endif // !UPDATECHECK_H
