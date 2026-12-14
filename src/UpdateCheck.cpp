#include "UpdateCheck.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>

#ifndef STORM_GITHUB_REPOSITORY
#define STORM_GITHUB_REPOSITORY "aminrazeghi/STORM"
#endif

namespace {

QString withoutV(const QString &version) {
  const QString trimmed = version.trimmed();
  return trimmed.startsWith(QLatin1Char('v')) || trimmed.startsWith(QLatin1Char('V')) ? trimmed.mid(1) : trimmed;
}

} // namespace

namespace UpdateCheck {

QString repository() { return QStringLiteral(STORM_GITHUB_REPOSITORY); }

QString latestReleaseApi(const QString &ownerAndName) {
  return QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(ownerAndName);
}

QString releasesPage(const QString &ownerAndName) { return QStringLiteral("https://github.com/%1/releases").arg(ownerAndName); }

Release parseLatestRelease(const QByteArray &json) {
  Release release;
  QJsonParseError parseError;
  const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
  if (!document.isObject()) {
    release.error = QStringLiteral("GitHub's reply is not a release: %1").arg(parseError.errorString());
    return release;
  }
  const QJsonObject object = document.object();
  const QString tag = object.value(QStringLiteral("tag_name")).toString();
  if (tag.isEmpty()) {
    // GitHub's own error, such as "Not Found" for a repository without releases
    const QString message = object.value(QStringLiteral("message")).toString();
    release.error = message.isEmpty() ? QStringLiteral("GitHub's reply names no release.") : QStringLiteral("GitHub: %1").arg(message);
    return release;
  }
  release.version = withoutV(tag);
  release.name = object.value(QStringLiteral("name")).toString();
  release.url = object.value(QStringLiteral("html_url")).toString();
  for (const QJsonValue &value : object.value(QStringLiteral("assets")).toArray()) {
    const QJsonObject asset = value.toObject();
    Asset file;
    file.name = asset.value(QStringLiteral("name")).toString();
    file.url = asset.value(QStringLiteral("browser_download_url")).toString();
    file.size = asset.value(QStringLiteral("size")).toInteger();
    if (!file.name.isEmpty() && !file.url.isEmpty())
      release.assets << file;
  }
  return release;
}

const Asset *findAsset(const Release &release, const QString &name) {
  for (const Asset &asset : release.assets)
    if (asset.name == name)
      return &asset;
  return nullptr;
}

int compareVersions(const QString &a, const QString &b) {
  // "0.2.0-rc1" is its numbers, then its suffix
  static const QRegularExpression kSplit(QStringLiteral(R"(^([0-9]+(?:\.[0-9]+)*)(.*)$)"));
  const QRegularExpressionMatch left = kSplit.match(withoutV(a));
  const QRegularExpressionMatch right = kSplit.match(withoutV(b));
  if (!left.hasMatch() || !right.hasMatch())
    return withoutV(a) == withoutV(b) ? 0 : (left.hasMatch() ? 1 : right.hasMatch() ? -1 : 0);
  const QStringList x = left.captured(1).split(QLatin1Char('.'));
  const QStringList y = right.captured(1).split(QLatin1Char('.'));
  for (qsizetype i = 0; i < qMax(x.size(), y.size()); ++i) {
    const qlonglong p = x.value(i, QStringLiteral("0")).toLongLong();
    const qlonglong q = y.value(i, QStringLiteral("0")).toLongLong();
    if (p != q)
      return p < q ? -1 : 1;
  }
  const QString suffixA = left.captured(2), suffixB = right.captured(2);
  if (suffixA == suffixB)
    return 0;
  // A prerelease (with a suffix) comes before its release
  if (suffixA.isEmpty())
    return 1;
  if (suffixB.isEmpty())
    return -1;
  return suffixA < suffixB ? -1 : 1;
}

} // namespace UpdateCheck
