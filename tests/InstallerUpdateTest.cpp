#include "InstallerUpdate.h"

#include "FakeFoamInstall.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace {

// A plain HTTP server on localhost: each path its contents, anything else 404; counts requests
class FileServer : public QObject {
public:
  QHash<QString, QByteArray> files;
  QHash<QString, int> requests;
  // Sends only this much of each file, then closes, as a dropped connection does
  qsizetype cutAfter = -1;

  FileServer() {
    m_server.listen(QHostAddress::LocalHost);
    QObject::connect(&m_server, &QTcpServer::newConnection, this, [this] {
      while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] { serve(socket); });
        QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
      }
    });
  }
  QString url(const QString &path) const { return QStringLiteral("http://127.0.0.1:%1/%2").arg(m_server.serverPort()).arg(path); }

private:
  void serve(QTcpSocket *socket) {
    QByteArray &request = m_pending[socket];
    request += socket->readAll();
    if (!request.contains("\r\n\r\n"))
      return;
    const QString path = QString::fromLatin1(request.split(' ').value(1)).mid(1);
    m_pending.remove(socket);
    ++requests[path];
    if (!files.contains(path)) {
      socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
      socket->disconnectFromHost();
      return;
    }
    const QByteArray body = files.value(path);
    socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nConnection: close\r\nContent-Length: " +
                  QByteArray::number(body.size()) + "\r\n\r\n");
    socket->write(cutAfter >= 0 ? body.left(cutAfter) : body);
    socket->disconnectFromHost();
  }

  QTcpServer m_server;
  QHash<QTcpSocket *, QByteArray> m_pending;
};

QByteArray sha256(const QByteArray &data) { return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex(); }

QByteArray readFile(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void writeFile(const QString &path, const QByteArray &contents) {
  QFile file(path);
  if (file.open(QIODevice::WriteOnly))
    file.write(contents);
}

struct Result {
  bool done = false;
  bool succeeded = false;
  QString file;
  QString message;
  QStringList stages;
  double lastFraction = -1;
};

Result download(InstallerDownload &downloader, const FileServer &server, const QString &target, const std::function<void()> &meanwhile = {}) {
  Result result;
  QObject::connect(&downloader, &InstallerDownload::progressChanged, &downloader, [&](double fraction, const QString &stage) {
    result.lastFraction = fraction;
    if (!result.stages.contains(stage))
      result.stages << stage;
  });
  QObject::connect(&downloader, &InstallerDownload::finished, &downloader, [&](bool succeeded, const QString &file, const QString &message) {
    result.done = true;
    result.succeeded = succeeded;
    result.file = file;
    result.message = message;
  });
  downloader.start(server.url(QFileInfo(target).fileName()), server.url("SHA256SUMS-windows.txt"), target, "STORM/test");
  if (meanwhile)
    meanwhile();
  pumpUntil([&] { return result.done; }, 10000);
  QObject::disconnect(&downloader, nullptr, nullptr, nullptr);
  return result;
}

const QString kInstaller = QStringLiteral("storm-0.3.0-windows-x86_64-setup.exe");

} // namespace

// The names package-windows.ps1 and the workflow give, and sha256sum's lines, which the
// workflow writes with two spaces in lower case
TEST(InstallerUpdateTest, TheInstallerAndItsChecksumAreFoundByName) {
  EXPECT_EQ(InstallerUpdate::installerName("0.3.0"), kInstaller);
  EXPECT_EQ(InstallerUpdate::checksumsName(), QStringLiteral("SHA256SUMS-windows.txt"));
  const QByteArray hex = sha256("installer");
  const QByteArray sums = "0000000000000000000000000000000000000000000000000000000000000000  other.exe\r\n" + hex.toUpper() +
                          " *" + kInstaller.toUtf8() + "\r\n";
  EXPECT_EQ(InstallerUpdate::checksumFor(sums, kInstaller), hex);
  EXPECT_TRUE(InstallerUpdate::checksumFor(sums, "storm-0.2.0-windows-x86_64-setup.exe").isEmpty());
  EXPECT_TRUE(InstallerUpdate::checksumFor("not a checksum  " + kInstaller.toUtf8(), kInstaller).isEmpty());
}

// Inno Setup leaves unins000.exe beside the program; a build or an unpacked copy has none
TEST(InstallerUpdateTest, OnlyAnInstalledStormCanUpdate) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  EXPECT_FALSE(InstallerUpdate::isInstalled(dir.path()));
  EXPECT_TRUE(InstallerUpdate::unavailableReason(dir.path()).contains("installer"));
  writeFile(QDir(dir.path()).filePath("unins000.exe"), "MZ");
  EXPECT_TRUE(InstallerUpdate::isInstalled(dir.path()));
  EXPECT_TRUE(InstallerUpdate::unavailableReason(dir.path()).isEmpty());
}

// Silent, its progress shown, STORM closed if it still runs, and started again with the project
TEST(InstallerUpdateTest, TheInstallerRunsSilentlyAndStartsStormAgain) {
  const QStringList arguments = InstallerUpdate::installerArguments("/cache/updates/install-0.3.0.log", "/projects/wing/wing.storm");
  for (const char *expected : {"/SILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/CLOSEAPPLICATIONS", "/RELAUNCH=yes"})
    EXPECT_TRUE(arguments.contains(QString::fromLatin1(expected))) << expected;
  EXPECT_TRUE(arguments.contains(QStringLiteral("/LOG=%1").arg(QDir::toNativeSeparators("/cache/updates/install-0.3.0.log"))));
  EXPECT_TRUE(arguments.contains(QStringLiteral("/OPEN=%1").arg(QDir::toNativeSeparators("/projects/wing/wing.storm"))));
  EXPECT_FALSE(InstallerUpdate::installerArguments("/l.log", {}).join(' ').contains("/OPEN"));
}

// What earlier updates left: installers up to this version go, the newest log stays
TEST(InstallerUpdateTest, OldInstallersAreRemovedOnceInstalled) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QDir folder(dir.path());
  for (const char *name : {"storm-0.2.0-windows-x86_64-setup.exe", "storm-0.3.0-windows-x86_64-setup.exe",
                           "storm-0.3.0-windows-x86_64-setup.exe.part", "storm-0.4.0-windows-x86_64-setup.exe",
                           "install-0.2.0.log", "install-0.3.0.log", "notes.txt"})
    writeFile(folder.filePath(name), "x");
  InstallerUpdate::removeOldDownloads(dir.path(), "0.3.0");
  QStringList left = folder.entryList(QDir::Files);
  left.sort();
  EXPECT_EQ(left, (QStringList{"install-0.3.0.log", "notes.txt", "storm-0.4.0-windows-x86_64-setup.exe"}));
}

TEST(InstallerUpdateTest, TheInstallerIsDownloadedAndCheckedAndUsedAgain) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  FileServer server;
  QByteArray installer(3 * 1024 * 1024, '\0');
  for (qsizetype i = 0; i < installer.size(); ++i)
    installer[i] = char(i * 7 % 251);
  server.files[kInstaller] = installer;
  server.files["SHA256SUMS-windows.txt"] = sha256(installer) + "  " + kInstaller.toUtf8() + "\n";
  const QString target = QDir(dir.path()).filePath("updates/" + kInstaller);

  InstallerDownload downloader;
  Result result = download(downloader, server, target);
  ASSERT_TRUE(result.succeeded) << result.message.toStdString();
  EXPECT_EQ(result.file, target);
  EXPECT_EQ(readFile(target), installer);
  EXPECT_FALSE(QFileInfo::exists(target + ".part"));
  EXPECT_DOUBLE_EQ(result.lastFraction, 1.0);
  EXPECT_TRUE(result.stages.contains("Downloading the installer"));
  EXPECT_EQ(server.requests.value(kInstaller), 1);

  // An update put off and asked for again: the installer there is checked, not downloaded
  result = download(downloader, server, target);
  ASSERT_TRUE(result.succeeded) << result.message.toStdString();
  EXPECT_EQ(server.requests.value(kInstaller), 1);
  EXPECT_EQ(server.requests.value("SHA256SUMS-windows.txt"), 2);
}

TEST(InstallerUpdateTest, AnInstallerThatIsNotTheOneListedIsNotKept) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString target = QDir(dir.path()).filePath(kInstaller);
  FileServer server;
  server.files[kInstaller] = "the real installer";
  server.files["SHA256SUMS-windows.txt"] = sha256("another installer") + "  " + kInstaller.toUtf8() + "\n";
  InstallerDownload downloader;

  // Its checksum differs
  Result result = download(downloader, server, target);
  EXPECT_FALSE(result.succeeded);
  EXPECT_TRUE(result.message.contains("checksum")) << result.message.toStdString();
  EXPECT_FALSE(QFileInfo::exists(target));
  EXPECT_FALSE(QFileInfo::exists(target + ".part"));

  // A file there before, not the one listed, is replaced by the one that is
  server.files["SHA256SUMS-windows.txt"] = sha256("the real installer") + "  " + kInstaller.toUtf8() + "\n";
  writeFile(target, "something else");
  result = download(downloader, server, target);
  ASSERT_TRUE(result.succeeded) << result.message.toStdString();
  EXPECT_EQ(readFile(target), QByteArray("the real installer"));

  // The checksums do not list it: nothing is downloaded
  QFile::remove(target);
  server.files["SHA256SUMS-windows.txt"] = sha256("x") + "  storm-0.2.0-windows-x86_64-setup.exe\n";
  server.requests.clear();
  result = download(downloader, server, target);
  EXPECT_FALSE(result.succeeded);
  EXPECT_TRUE(result.message.contains("do not list")) << result.message.toStdString();
  EXPECT_EQ(server.requests.value(kInstaller), 0);

  // No checksums at all
  server.files.remove("SHA256SUMS-windows.txt");
  result = download(downloader, server, target);
  EXPECT_FALSE(result.succeeded);
  EXPECT_TRUE(result.message.contains("checksums")) << result.message.toStdString();

  // A connection that drops part way
  server.files["SHA256SUMS-windows.txt"] = sha256("the real installer") + "  " + kInstaller.toUtf8() + "\n";
  server.cutAfter = 5;
  result = download(downloader, server, target);
  EXPECT_FALSE(result.succeeded);
  EXPECT_FALSE(QFileInfo::exists(target));
  EXPECT_FALSE(QFileInfo::exists(target + ".part"));
}

TEST(InstallerUpdateTest, AStoppedDownloadLeavesNothing) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString target = QDir(dir.path()).filePath(kInstaller);
  FileServer server;
  server.files[kInstaller] = QByteArray(64 * 1024 * 1024, 'x');
  server.files["SHA256SUMS-windows.txt"] = sha256(server.files[kInstaller]) + "  " + kInstaller.toUtf8() + "\n";
  InstallerDownload downloader;
  bool started = false;
  QObject::connect(&downloader, &InstallerDownload::progressChanged, &downloader, [&](double fraction, const QString &) {
    if (fraction > 0 && fraction < 1 && !started) {
      started = true;
      downloader.cancel();
    }
  });
  const Result result = download(downloader, server, target);
  EXPECT_FALSE(result.succeeded);
  EXPECT_TRUE(started);
  EXPECT_TRUE(result.message.contains("stopped")) << result.message.toStdString();
  EXPECT_FALSE(QFileInfo::exists(target));
  EXPECT_FALSE(QFileInfo::exists(target + ".part"));
  EXPECT_FALSE(downloader.running());
}
