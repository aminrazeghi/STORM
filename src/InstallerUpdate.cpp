#include "InstallerUpdate.h"

#include "UpdateCheck.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

namespace InstallerUpdate {

QString installerName(const QString &version) { return QStringLiteral("storm-%1-windows-x86_64-setup.exe").arg(version); }

QString checksumsName() { return QStringLiteral("SHA256SUMS-windows.txt"); }

QByteArray checksumFor(const QByteArray &sums, const QString &fileName) {
  static const QRegularExpression line(QStringLiteral("^([0-9A-Fa-f]{64}) [ *](.+)$"));
  for (const QByteArray &raw : sums.split('\n')) {
    const QRegularExpressionMatch match = line.match(QString::fromUtf8(raw).trimmed());
    if (match.hasMatch() && match.captured(2).trimmed() == fileName)
      return match.captured(1).toLower().toLatin1();
  }
  return {};
}

QByteArray fileSha256(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly))
    return {};
  QCryptographicHash hash(QCryptographicHash::Sha256);
  if (!hash.addData(&file))
    return {};
  return hash.result().toHex();
}

bool isInstalled(const QString &appDir) { return QFileInfo(QDir(appDir).filePath(QStringLiteral("unins000.exe"))).isFile(); }

QString unavailableReason(const QString &appDir) {
  if (!isInstalled(appDir))
    return QObject::tr("This STORM was not installed by its installer (%1 has no unins000.exe), so it cannot update itself; "
                       "download the new version from its release page.")
        .arg(QDir::toNativeSeparators(appDir));
  return {};
}

QString downloadDirectory() {
  return QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).filePath(QStringLiteral("updates"));
}

void removeOldDownloads(const QString &dir, const QString &currentVersion) {
  static const QRegularExpression installer(QStringLiteral(R"(^storm-(.+)-windows-x86_64-setup\.exe(?:\.part)?$)"));
  static const QRegularExpression log(QStringLiteral(R"(^install-(.+)\.log$)"));
  const QDir folder(dir);
  for (const QString &name : folder.entryList(QDir::Files)) {
    QRegularExpressionMatch match = installer.match(name);
    if (match.hasMatch() && UpdateCheck::compareVersions(match.captured(1), currentVersion) <= 0) {
      QFile::remove(folder.filePath(name));
      continue;
    }
    match = log.match(name);
    if (match.hasMatch() && UpdateCheck::compareVersions(match.captured(1), currentVersion) < 0)
      QFile::remove(folder.filePath(name));
  }
}

QStringList installerArguments(const QString &logFile, const QString &projectFile) {
  // /SILENT, not /VERYSILENT: the installer's progress shows while STORM is closed
  QStringList arguments{QStringLiteral("/SILENT"), QStringLiteral("/SUPPRESSMSGBOXES"), QStringLiteral("/NORESTART"),
                        QStringLiteral("/CLOSEAPPLICATIONS"), QStringLiteral("/LOG=%1").arg(QDir::toNativeSeparators(logFile)),
                        QStringLiteral("/RELAUNCH=yes")};
  if (!projectFile.isEmpty())
    arguments << QStringLiteral("/OPEN=%1").arg(QDir::toNativeSeparators(projectFile));
  return arguments;
}

} // namespace InstallerUpdate

InstallerDownload::InstallerDownload(QObject *parent) : QObject(parent), m_network(new QNetworkAccessManager(this)) {}

InstallerDownload::~InstallerDownload() {
  if (m_reply)
    m_reply->abort();
  if (m_part) {
    m_part->close();
    QFile::remove(m_part->fileName());
  }
}

QNetworkReply *InstallerDownload::get(const QString &url) {
  QNetworkRequest request{QUrl(url)};
  // Nothing of the user's: the program's name and version
  request.setHeader(QNetworkRequest::UserAgentHeader, m_userAgent);
  // A stalled transfer ends; a slow one goes on
  request.setTransferTimeout(60000);
  QNetworkReply *reply = m_network->get(request);
  m_reply = reply;
  return reply;
}

void InstallerDownload::start(const QString &installerUrl, const QString &checksumsUrl, const QString &target, const QString &userAgent) {
  if (running())
    return;
  m_installerUrl = installerUrl;
  m_target = target;
  m_userAgent = userAgent;
  m_expected.clear();
  m_cancelled = false;
  m_writeFailed = false;
  emit progressChanged(-1, tr("Reading the release's checksums"));
  QNetworkReply *reply = get(checksumsUrl);
  connect(reply, &QNetworkReply::finished, this, [this, reply] { checksumsReceived(reply); });
}

void InstallerDownload::checksumsReceived(QNetworkReply *reply) {
  reply->deleteLater();
  if (m_cancelled) {
    fail(tr("The update was stopped; this version is unchanged."));
    return;
  }
  if (reply->error() != QNetworkReply::NoError) {
    fail(tr("Could not download the release's checksums: %1").arg(reply->errorString()));
    return;
  }
  const QString name = QFileInfo(m_target).fileName();
  m_expected = InstallerUpdate::checksumFor(reply->readAll(), name);
  if (m_expected.isEmpty()) {
    fail(tr("The release's checksums do not list %1, so it cannot be checked and was not downloaded.").arg(name));
    return;
  }
  // Downloaded before (an update put off): used again if it is still the one listed
  if (QFileInfo(m_target).isFile() && InstallerUpdate::fileSha256(m_target) == m_expected) {
    const QString target = m_target;
    m_target.clear();
    emit finished(true, target, tr("The installer was downloaded already: %1").arg(target));
    return;
  }
  QDir().mkpath(QFileInfo(m_target).absolutePath());
  m_part = new QFile(m_target + QStringLiteral(".part"), this);
  if (!m_part->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    const QString message = tr("Could not write the installer to %1: %2").arg(m_part->fileName(), m_part->errorString());
    delete m_part;
    m_part = nullptr;
    fail(message);
    return;
  }
  m_hash.reset();
  emit progressChanged(-1, tr("Downloading the installer"));
  QNetworkReply *download = get(m_installerUrl);
  connect(download, &QNetworkReply::readyRead, this, [this, download] {
    if (!m_part)
      return;
    const QByteArray data = download->readAll();
    m_hash.addData(data);
    if (m_part->write(data) != data.size()) {
      m_writeFailed = true;
      download->abort();
    }
  });
  connect(download, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
    emit progressChanged(total > 0 ? double(received) / double(total) : -1, tr("Downloading the installer"));
  });
  connect(download, &QNetworkReply::finished, this, [this, download] { installerReceived(download); });
}

void InstallerDownload::installerReceived(QNetworkReply *reply) {
  reply->deleteLater();
  if (!m_part)
    return;
  const QByteArray rest = reply->readAll();
  m_hash.addData(rest);
  const bool written = !m_writeFailed && m_part->write(rest) == rest.size() && m_part->flush();
  const QString writeError = m_part->errorString();
  m_part->close();
  const QString part = m_part->fileName();
  delete m_part;
  m_part = nullptr;
  if (!written) {
    QFile::remove(part);
    fail(tr("Could not write the installer to %1: %2").arg(part, writeError));
    return;
  }
  if (m_cancelled) {
    QFile::remove(part);
    fail(tr("The update was stopped; this version is unchanged."));
    return;
  }
  if (reply->error() != QNetworkReply::NoError) {
    QFile::remove(part);
    fail(tr("Could not download the installer: %1").arg(reply->errorString()));
    return;
  }
  if (m_hash.result().toHex() != m_expected) {
    QFile::remove(part);
    fail(tr("The installer downloaded is not the one the release lists (its checksum differs), so it was not kept."));
    return;
  }
  QFile::remove(m_target);
  if (!QFile::rename(part, m_target)) {
    QFile::remove(part);
    fail(tr("Could not keep the installer as %1.").arg(m_target));
    return;
  }
  const QString target = m_target;
  m_target.clear();
  emit progressChanged(1, tr("Downloading the installer"));
  emit finished(true, target, tr("Downloaded and checked: %1").arg(target));
}

void InstallerDownload::cancel() {
  if (!running())
    return;
  m_cancelled = true;
  if (m_reply)
    m_reply->abort();
}

void InstallerDownload::fail(const QString &message) {
  m_target.clear();
  emit finished(false, {}, message);
}
