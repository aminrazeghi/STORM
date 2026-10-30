#include "ShellRunner.h"
#include "cfdengine/FoamEnvironment.h"

#include <QDateTime>
#include <QProcessEnvironment>

ShellRunner::ShellRunner(QObject *parent) : QObject(parent) {
  m_process = new QProcess(this);
  m_process->setProcessChannelMode(QProcess::SeparateChannels);

  connect(m_process, &QProcess::readyReadStandardOutput, this,
          &ShellRunner::onReadyReadStdout);
  connect(m_process, &QProcess::readyReadStandardError, this,
          &ShellRunner::onReadyReadStderr);
  connect(m_process,
          QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
          &ShellRunner::onFinished);
}

ShellRunner::~ShellRunner() {
  endRunningProcess();
}

QString ShellRunner::output() const { return m_output; }

bool ShellRunner::isRunning() const {
  return m_process->state() != QProcess::NotRunning;
}

void ShellRunner::run(const QString &command) {
  endRunningProcess();

  // Print a header so multiple runs are easy to tell apart in the console
  QString timestamp = QDateTime::currentDateTime().toString("hh:mm:ss");
  appendText(QString("─── [%1] $ %2\n").arg(timestamp, command));

  // A previous runFoam leaves OpenFOAM's environment on the process
  m_process->setProcessEnvironment(QProcessEnvironment::systemEnvironment());
  m_runningFoam = false;
  m_process->start("sh", {"-c", command});

  if (!m_process->waitForStarted(3000)) {
    appendText(QString("[error] Failed to start process: %1\n")
                   .arg(m_process->errorString()));
    return;
  }
  emit runningChanged();
}

void ShellRunner::setFoamBashrc(const QString &path) {
  if (m_foamBashrc == path)
    return;
  m_foamBashrc = path;
  m_foam.reset();
}

void ShellRunner::runFoam(const QString &program, const QStringList &arguments,
                          int processors) {
  endRunningProcess();

  if (!m_foam)
    m_foam = std::make_unique<FoamEnvironment>(m_foamBashrc);
  if (!m_foam->found()) {
    appendText(QString("[error] %1\n").arg(m_foam->error()));
    m_foam.reset(); // try again next time: the installation may be fixed by then
    return;
  }

  m_runningFoam = true;
  const QString line = m_foam->start(m_process, {program, arguments, processors});

  QString timestamp = QDateTime::currentDateTime().toString("hh:mm:ss");
  appendText(QString("─── [%1] $ %2\n").arg(timestamp, line));

  if (!m_process->waitForStarted(3000)) {
    appendText(QString("[error] Failed to start process: %1\n")
                   .arg(m_process->errorString()));
    return;
  }
  emit runningChanged();
}

void ShellRunner::stop() {
  if (m_process->state() == QProcess::NotRunning)
    return;
  if (m_runningFoam)
    FoamEnvironment::stop(m_process);
  else
    m_process->kill();
}

void ShellRunner::appendLog(const QString &text) { appendText(text); }

void ShellRunner::clear() {
  m_output.clear();
  emit outputChanged();
}

// ── private slots ────────────────────────────────────────────────────────────

void ShellRunner::onReadyReadStdout() {
  const QByteArray data = m_process->readAllStandardOutput();
  appendText(QString::fromLocal8Bit(data));
}

void ShellRunner::onReadyReadStderr() {
  const QByteArray data = m_process->readAllStandardError();
  // Prefix stderr lines so they are distinguishable
  QString text = QString::fromLocal8Bit(data);
  // Mark each line with [err]
  QStringList lines = text.split('\n');
  QString marked;
  for (int i = 0; i < lines.size(); ++i) {
    if (i == lines.size() - 1 && lines[i].isEmpty())
      break; // trailing newline — skip
    marked += "[err] " + lines[i] + "\n";
  }
  appendText(marked);
}

void ShellRunner::onFinished(int exitCode, QProcess::ExitStatus status) {
  Q_UNUSED(status)
  appendText(QString("─── exit %1\n").arg(exitCode));
  emit runningChanged();
}

// ── private helpers
// ───────────────────────────────────────────────────────────

void ShellRunner::endRunningProcess() {
  if (m_process->state() == QProcess::NotRunning)
    return;
  if (m_runningFoam) {
    FoamEnvironment::stop(m_process);
    if (m_process->waitForFinished(2000))
      return;
  }
  m_process->kill();
  m_process->waitForFinished(2000);
}

void ShellRunner::appendText(const QString &text) {
  m_output += text;
  emit outputChanged();
}
