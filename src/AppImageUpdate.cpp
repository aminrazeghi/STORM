#include "AppImageUpdate.h"

#include "TerminalLauncher.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

namespace AppImageUpdate {

QString toolRelease() { return QStringLiteral("2.0.0-alpha-1-20251018"); }

QString toolUrl() {
  return QStringLiteral("https://github.com/AppImageCommunity/AppImageUpdate/releases/download/%1/appimageupdatetool-x86_64.AppImage")
      .arg(toolRelease());
}

QByteArray toolSha256() { return QByteArrayLiteral("d976cdac667b03dee8cb23fb95ef74b042c406c5cbab3ff294d2b16efeaff84f"); }

bool toolIsValid(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly))
    return false;
  QCryptographicHash hash(QCryptographicHash::Sha256);
  if (!hash.addData(&file))
    return false;
  return hash.result().toHex() == toolSha256();
}

QString toolCachePath() {
  return QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
      .filePath(QStringLiteral("appimageupdatetool-%1.AppImage").arg(toolRelease()));
}

bool hasReleaseName(const QString &fileName) {
  static const QRegularExpression name(QStringLiteral("^storm-[0-9][0-9A-Za-z.~+-]*-x86_64\\.AppImage$"));
  return name.match(fileName).hasMatch();
}

QStringList toolArguments(const QString &appImage, const QString &updateInformation) {
  QStringList arguments;
  arguments << (hasReleaseName(QFileInfo(appImage).fileName()) ? QStringLiteral("--remove-old") : QStringLiteral("--overwrite"));
  if (!updateInformation.isEmpty())
    arguments << QStringLiteral("--update-info") << updateInformation;
  arguments << appImage;
  return arguments;
}

QString unavailableReason(const QString &appImage) {
#ifndef Q_OS_LINUX
  Q_UNUSED(appImage);
  return QObject::tr("STORM updates itself only as the Linux AppImage; download the new version from its release page.");
#else
  if (appImage.isEmpty())
    return QObject::tr("This STORM was not started from an AppImage, so it cannot update itself; download the new version "
                       "from its release page, or update it as it was installed.");
  const QFileInfo file(appImage);
  if (!file.isFile())
    return QObject::tr("The AppImage this STORM started from (%1) is no longer there.").arg(appImage);
  if (!QFileInfo(file.absolutePath()).isWritable())
    return QObject::tr("The folder of %1 cannot be written to, so the new version cannot be put there; download it from its "
                       "release page.")
        .arg(appImage);
  return {};
#endif
}

void readOutput(const QString &text, Progress &progress, QString &pending) {
  static const QRegularExpression escape(QStringLiteral("\x1b\\[[0-9;]*[A-Za-z]"));
  // "67.63% done (118.32 of 174.96 MiB)...", which the next message may follow on the same line
  static const QRegularExpression percent(QStringLiteral("^([0-9]+(?:\\.[0-9]+)?)% done.*?\\.\\.\\."));
  pending += text;
  qsizetype start = 0;
  for (qsizetype i = 0; i < pending.size(); ++i) {
    if (pending[i] != QLatin1Char('\n') && pending[i] != QLatin1Char('\r'))
      continue;
    QString line = pending.mid(start, i - start);
    start = i + 1;
    line.remove(escape);
    line = line.trimmed();
    while (true) {
      const QRegularExpressionMatch match = percent.match(line);
      if (!match.hasMatch())
        break;
      progress.fraction = qBound(0.0, match.captured(1).toDouble() / 100, 1.0);
      line = line.mid(match.capturedLength()).trimmed();
    }
    if (line.isEmpty())
      continue;
    const QString zsync = QStringLiteral("zsync2: ");
    const bool fromZsync = line.startsWith(zsync);
    const QString said = fromZsync ? line.mid(zsync.size()) : line;
    if (said.startsWith(QLatin1String("Checking for updates"))) {
      progress.stage = QObject::tr("Checking for the update");
      progress.fraction = -1;
    } else if (said.startsWith(QLatin1String("Target file: "))) {
      progress.target = said.mid(13).trimmed();
    } else if (said.startsWith(QLatin1String("Reading seed file"))) {
      progress.stage = QObject::tr("Reading what this version already has");
      progress.fraction = -1;
    } else if (said.startsWith(QLatin1String("Fetching remaining blocks"))) {
      progress.stage = QObject::tr("Downloading what changed");
      progress.fraction = -1;
    } else if (said.startsWith(QLatin1String("Verifying downloaded file"))) {
      progress.stage = QObject::tr("Verifying the new version");
      progress.fraction = -1;
    } else if (said.startsWith(QLatin1String("Update successful."))) {
      progress.succeeded = true;
      progress.fraction = 1;
      for (const QString &prefix : {QStringLiteral("New file created: "), QStringLiteral("Updated existing file ")}) {
        const qsizetype at = said.indexOf(prefix);
        if (at >= 0)
          progress.target = said.mid(at + prefix.size()).trimmed();
      }
    } else if (said.startsWith(QLatin1String("Update failed"))) {
      progress.failed = true;
    } else if (said.contains(QLatin1String("fail"), Qt::CaseInsensitive) || said.contains(QLatin1String("error"), Qt::CaseInsensitive) ||
               said.startsWith(QLatin1String("Could not"))) {
      progress.error = said;
    }
  }
  pending.remove(0, start);
  // A progress line is complete at its "...", before whatever ends its line arrives
  pending.remove(escape);
  while (true) {
    const QRegularExpressionMatch match = percent.match(pending);
    if (!match.hasMatch())
      break;
    progress.fraction = qBound(0.0, match.captured(1).toDouble() / 100, 1.0);
    pending.remove(0, match.capturedLength());
  }
}

} // namespace AppImageUpdate

AppImageUpdater::AppImageUpdater(QObject *parent) : QObject(parent) {}

bool AppImageUpdater::running() const { return m_process && m_process->state() != QProcess::NotRunning; }

void AppImageUpdater::start(const QString &tool, const QString &appImage, const QString &updateInformation) {
  if (running())
    return;
  if (m_process)
    m_process->deleteLater();
  m_process = new QProcess(this);
  m_appImage = appImage;
  m_pending.clear();
  m_progress = {};
  m_cancelled = false;
  m_targetExisted = true;
  QProcessEnvironment environment = TerminalLauncher::externalEnvironment();
  // The tool is an AppImage itself: run it from its contents, so it needs no FUSE
  environment.insert(QStringLiteral("APPIMAGE_EXTRACT_AND_RUN"), QStringLiteral("1"));
  m_process->setProcessEnvironment(environment);
  m_process->setProcessChannelMode(QProcess::MergedChannels);
  m_process->setWorkingDirectory(QFileInfo(appImage).absolutePath());
  connect(m_process, &QProcess::readyRead, this, [this] {
    const double fraction = m_progress.fraction;
    const QString stage = m_progress.stage;
    const QString target = m_progress.target;
    AppImageUpdate::readOutput(QString::fromLocal8Bit(m_process->readAll()), m_progress, m_pending);
    // The tool names the file before writing it (to .part, renamed at the end)
    if (target.isEmpty() && !m_progress.target.isEmpty())
      m_targetExisted = QFileInfo::exists(m_progress.target);
    if (m_progress.fraction != fraction || m_progress.stage != stage)
      emit progressChanged(m_progress.fraction, m_progress.stage);
  });
  connect(m_process, &QProcess::finished, this, &AppImageUpdater::finish);
  connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart)
      finish(-1, QProcess::CrashExit);
  });
  m_progress.stage = tr("Starting the update");
  emit progressChanged(-1, m_progress.stage);
  m_process->start(tool, AppImageUpdate::toolArguments(appImage, updateInformation));
}

void AppImageUpdater::cancel() {
  if (!running())
    return;
  m_cancelled = true;
  m_process->terminate();
  QTimer::singleShot(3000, m_process, [process = m_process] {
    if (process->state() != QProcess::NotRunning)
      process->kill();
  });
}

void AppImageUpdater::finish(int exitCode, QProcess::ExitStatus status) {
  if (!m_process || m_appImage.isEmpty())
    return;
  if (m_process->bytesAvailable() > 0)
    AppImageUpdate::readOutput(QString::fromLocal8Bit(m_process->readAll()), m_progress, m_pending);
  AppImageUpdate::readOutput(QStringLiteral("\n"), m_progress, m_pending);
  const QString appImage = m_appImage;
  m_appImage.clear();
  const bool succeeded = !m_cancelled && status == QProcess::NormalExit && exitCode == 0 && m_progress.succeeded &&
                         !m_progress.target.isEmpty() && QFileInfo(m_progress.target).isFile();
  if (succeeded) {
    // A replacement in place keeps the old file as .zs-old
    QFile::remove(appImage + QStringLiteral(".zs-old"));
    emit finished(true, m_progress.target, tr("Updated: %1").arg(m_progress.target));
    return;
  }
  // What a failed or stopped download leaves
  for (const QString &file : {m_progress.target, appImage}) {
    if (file.isEmpty())
      continue;
    if (file != appImage && !m_targetExisted)
      QFile::remove(file);
    QFile::remove(file + QStringLiteral(".part"));
  }
  QString message;
  if (m_cancelled)
    message = tr("The update was stopped; this version is unchanged.");
  else if (status == QProcess::CrashExit && exitCode == -1 && m_process->error() == QProcess::FailedToStart)
    message = tr("The updater could not start: %1").arg(m_process->errorString());
  else
    message = tr("The update failed%1; this version is unchanged.")
                  .arg(m_progress.error.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(m_progress.error));
  emit finished(false, {}, message);
}
