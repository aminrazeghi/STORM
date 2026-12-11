#include "FoamJobRunner.h"

#include "solvers/ForkAdapter.h"

#include <QDateTime>
#include <QDir>
#include <QStorageInfo>
#include <QTimer>

namespace {
constexpr int kKillAfterCancelMs = 5000;
}

FoamJobRunner::FoamJobRunner(QObject *parent) : QObject(parent) {
  m_process = new QProcess(this);
  // One stream, so the log keeps the order the program wrote its output in
  m_process->setProcessChannelMode(QProcess::MergedChannels);

  m_killTimer = new QTimer(this);
  m_killTimer->setSingleShot(true);
  m_killTimer->setInterval(kKillAfterCancelMs);
  connect(m_killTimer, &QTimer::timeout, m_process, &QProcess::kill);

  connect(m_process, &QProcess::readyReadStandardOutput, this, &FoamJobRunner::onReadyRead);
  connect(m_process, &QProcess::errorOccurred, this, &FoamJobRunner::onErrorOccurred);
  connect(m_process, &QProcess::finished, this, &FoamJobRunner::onFinished);
}

FoamJobRunner::~FoamJobRunner() {
  // Not during destruction: these would call into a half-destroyed object
  m_process->disconnect(this);
  if (m_process->state() != QProcess::NotRunning) {
    FoamEnvironment::stop(m_process);
    if (!m_process->waitForFinished(2000)) {
      m_process->kill();
      m_process->waitForFinished(2000);
    }
  }
}

void FoamJobRunner::setFoamBashrc(const QString &path) {
  if (m_foamBashrc == path)
    return;
  m_foamBashrc = path;
  m_foam.reset();
}

bool FoamJobRunner::run(const QString &program, const QStringList &arguments,
                        const QString &workingDirectory, int processors) {
  if (isRunning()) {
    emitOutput(QStringLiteral("[error] %1 is still running. Stop it before starting %2.\n")
                   .arg(m_program, program));
    return false;
  }

  m_program = program;
  m_exitCode = 0;
  m_errorString.clear();
  m_logFilePath.clear();
  m_cancelRequested = false;
  m_wroteOutput = false;
  m_processors = processors;

  if (!m_foam)
    m_foam = std::make_unique<FoamEnvironment>(m_foamBashrc);
  if (!m_foam->found()) {
    const QString error = m_foam->error();
    m_foam.reset(); // try again next time: the installation may be fixed by then
    finish(State::Failed, {}, error);
    return true;
  }

  if (!workingDirectory.isEmpty()) {
    if (!QDir(workingDirectory).exists()) {
      finish(State::Failed, {}, QStringLiteral("Case directory does not exist: ") + workingDirectory);
      return true;
    }
    if (const QString problem = foamPathProblem(workingDirectory); !problem.isEmpty()) {
      finish(State::Failed, {},
             QStringLiteral("OpenFOAM cannot use this case: %1 %2. Move the project to a folder without them.")
                 .arg(workingDirectory, problem));
      return true;
    }
    if (!openLogFile(workingDirectory, program)) {
      finish(State::Failed, {}, QStringLiteral("Cannot write log file: ") + m_logFile.fileName());
      return true;
    }
    m_process->setWorkingDirectory(workingDirectory);
  } else {
    m_process->setWorkingDirectory(QString());
  }

  // In each log, so it says which OpenFOAM produced it
  emitOutput(QStringLiteral("OpenFOAM %1 at %2\n").arg(m_foam->version().toString(), m_foam->root()));
  m_state = State::Running;
  const QString line = m_foam->start(m_process, {program, arguments, processors});
  emitOutput(QStringLiteral("─── [%1] $ %2\n")
                 .arg(QDateTime::currentDateTime().toString("hh:mm:ss"), line));
  emit started(program, arguments, workingDirectory, processors, m_foam->version().toString());
  emit stateChanged();
  return true;
}

const FoamEnvironment *FoamJobRunner::environment() {
  if (!m_foam)
    m_foam = std::make_unique<FoamEnvironment>(m_foamBashrc);
  if (!m_foam->found()) {
    m_foam.reset();
    return nullptr;
  }
  return m_foam.get();
}

void FoamJobRunner::cancel() {
  if (!isRunning())
    return;
  m_cancelRequested = true;
  FoamEnvironment::stop(m_process);
  m_killTimer->start();
}

void FoamJobRunner::onReadyRead() {
  const QString text = QString::fromLocal8Bit(m_process->readAllStandardOutput());
  m_wroteOutput = m_wroteOutput || !text.trimmed().isEmpty();
  emitOutput(text);
}

void FoamJobRunner::onErrorOccurred(QProcess::ProcessError error) {
  // Other errors are followed by finished()
  if (error != QProcess::FailedToStart || !isRunning())
    return;
  finish(State::Failed, {},
         QStringLiteral("Could not start %1: %2").arg(m_program, m_process->errorString()));
}

void FoamJobRunner::onFinished(int exitCode, QProcess::ExitStatus status) {
  if (!isRunning())
    return;
  onReadyRead();
  m_exitCode = exitCode;
  if (m_cancelRequested) {
    finish(State::Cancelled, QStringLiteral("─── cancelled\n"));
  } else if (status == QProcess::CrashExit) {
    finish(State::Failed, {}, crashMessage());
  } else if (exitCode != 0) {
    finish(State::Failed, QStringLiteral("─── exit %1\n").arg(exitCode),
           QStringLiteral("%1 failed with exit code %2.").arg(m_program).arg(exitCode));
  } else {
    finish(State::Completed, QStringLiteral("─── exit 0\n"));
  }
}

QString FoamJobRunner::crashMessage() const {
  if (m_wroteOutput)
    return QStringLiteral("%1 crashed.").arg(m_program);
  // Nothing at all, not even OpenFOAM's banner: it died as it started. Through MPI that is
  // most often Open MPI unable to make its session files in the temporary folder, as when
  // that disk is full (both an 8-process snappyHexMesh and interFoam, with /tmp full)
  QString message = QStringLiteral("%1 crashed before writing anything.").arg(m_program);
  if (m_processors > 1) {
    const QString temp = QDir::tempPath();
    const QStorageInfo storage(temp);
    message += QStringLiteral(" MPI may not have started: it keeps its files in %1").arg(temp);
    if (storage.isValid() && storage.bytesAvailable() >= 0)
      message += QStringLiteral(", which has %1 MB free").arg(storage.bytesAvailable() / (1024 * 1024));
    message += QStringLiteral(".");
  }
  return message;
}

void FoamJobRunner::emitOutput(const QString &text) {
  if (m_logFile.isOpen()) {
    m_logFile.write(text.toLocal8Bit());
    m_logFile.flush();
  }
  emit outputReceived(text);
}

void FoamJobRunner::finish(State state, const QString &status, const QString &error) {
  m_killTimer->stop();
  if (!status.isEmpty())
    emitOutput(status);
  if (!error.isEmpty()) {
    m_errorString = error;
    emitOutput(QStringLiteral("[error] %1\n").arg(error));
  }
  m_logFile.close();
  m_state = state;
  emit stateChanged();
}

bool FoamJobRunner::openLogFile(const QString &workingDirectory, const QString &program) {
  const QDir logs(QDir(workingDirectory).filePath(QStringLiteral("logs")));
  const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss");
  QString path = logs.filePath(QStringLiteral("%1-%2.log").arg(program, stamp));
  // Never overwrite the log of an earlier run
  for (int attempt = 2; QFile::exists(path); ++attempt)
    path = logs.filePath(QStringLiteral("%1-%2-%3.log").arg(program, stamp).arg(attempt));

  m_logFile.setFileName(path);
  if (!logs.exists() && !QDir().mkpath(logs.path()))
    return false;
  if (!m_logFile.open(QIODevice::WriteOnly))
    return false;
  m_logFilePath = path;
  return true;
}
