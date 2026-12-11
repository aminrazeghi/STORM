#include "ShellRunner.h"

#include "ConsoleLines.h"

#include <QDateTime>

#include <utility>

ShellRunner::ShellRunner(QObject *parent) : QObject(parent) {
  m_lines = new ConsoleLines(this);
  m_batch = new QTimer(this);
  m_batch->setSingleShot(true);
  m_batch->setInterval(kBatchMs);
  connect(m_batch, &QTimer::timeout, this, &ShellRunner::flush);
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
  if (m_process->state() != QProcess::NotRunning) {
    m_process->kill();
    m_process->waitForFinished(2000);
  }
}

QString ShellRunner::output() const { return m_output + m_pending; }

bool ShellRunner::isRunning() const {
  return m_process->state() != QProcess::NotRunning;
}

void ShellRunner::run(const QString &command) {
  if (m_process->state() != QProcess::NotRunning) {
    m_process->kill();
    m_process->waitForFinished(2000);
  }

  // Print a header so multiple runs are easy to tell apart in the console
  QString timestamp = QDateTime::currentDateTime().toString("hh:mm:ss");
  appendText(QString("─── [%1] $ %2\n").arg(timestamp, command));

  m_process->start("sh", {"-c", command});

  if (!m_process->waitForStarted(3000)) {
    appendText(QString("[error] Failed to start process: %1\n")
                   .arg(m_process->errorString()));
    return;
  }
  emit runningChanged();
}

void ShellRunner::stop() {
  if (m_process->state() != QProcess::NotRunning) {
    m_process->kill();
  }
}

void ShellRunner::appendLog(const QString &text) { appendText(text); }

void ShellRunner::clear() {
  m_batch->stop();
  m_output.clear();
  m_pending.clear();
  m_lines->clear();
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

void ShellRunner::appendText(const QString &text) {
  if (text.isEmpty())
    return;
  m_pending += text;
  if (!m_batch->isActive())
    m_batch->start();
}

void ShellRunner::flush() {
  if (m_pending.isEmpty())
    return;
  const QString batch = std::exchange(m_pending, QString());
  m_output += batch;
  m_lines->append(batch);
  emit outputAppended(batch);
  // Trimmed by a quarter at a time, so the Console removes text rarely
  if (m_output.size() > kKeptChars) {
    qsizetype cut = m_output.size() - kKeptChars * 3 / 4;
    const qsizetype line = m_output.indexOf(QLatin1Char('\n'), cut);
    if (line >= 0)
      cut = line + 1;
    m_output.remove(0, cut);
    emit outputTrimmed(int(cut));
  }
}
