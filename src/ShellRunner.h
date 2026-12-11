#ifndef SHELLRUNNER_H
#define SHELLRUNNER_H

#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>

#include "ConsoleLines.h"

/**
 * ShellRunner — runs shell commands asynchronously and keeps the Console's text:
 * their stdout/stderr, Logger's lines, and OpenFOAM's output. Register as a QML singleton.
 *
 * The text arrives in many small pieces (a solver prints a few lines a step), so it is
 * passed on in batches, at most every kBatchMs (outputAppended), for the Console to
 * append: binding a TextArea to the whole of it laid out megabytes on every piece and
 * stalled the window. Only the last kKeptChars are kept (the logs have all of it), cut
 * at a line, with outputTrimmed saying how many characters left the front.
 *
 * The Console draws `lines`, a list model of the same text, so only the lines on
 * screen become items (a TextArea of it all rebuilt its whole geometry on every line).
 *
 * Usage from QML:
 *   ShellRunner.run("ls -la /tmp")
 *   ListView { model: ShellRunner.lines; delegate: Text { text: model.text } }
 */
class ShellRunner : public QObject {
  Q_OBJECT

  // The text kept, read once by the Console; outputChanged only when it is cleared
  Q_PROPERTY(QString output READ output NOTIFY outputChanged)
  Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
  // The same text as lines, for the Console's ListView
  Q_PROPERTY(ConsoleLines *lines READ lines CONSTANT)

public:
  // How often new text is passed on, and how much is kept
  static constexpr int kBatchMs = 100;
  static constexpr int kKeptChars = 400000;

  explicit ShellRunner(QObject *parent = nullptr);
  ~ShellRunner() override;

  QString output() const;
  bool isRunning() const;
  ConsoleLines *lines() const { return m_lines; }

  /** Start a shell command. Previous output is kept; a separator line is
   *  prepended so consecutive runs are visually distinct in the console. */
  Q_INVOKABLE void run(const QString &command);

  /** Kill the running process immediately. */
  Q_INVOKABLE void stop();

  /** Clear accumulated output. */
  Q_INVOKABLE void clear();

  /** Append a log line (e.g. from Logger) to the console output. */
  Q_INVOKABLE void appendLog(const QString &text);

signals:
  void outputChanged();
  // Text added since the last batch, to append
  void outputAppended(const QString &text);
  // The first count characters were dropped, to keep the text within kKeptChars
  void outputTrimmed(int count);
  void runningChanged();

private slots:
  void onReadyReadStdout();
  void onReadyReadStderr();
  void onFinished(int exitCode, QProcess::ExitStatus status);

private:
  void appendText(const QString &text);
  void flush();

  QProcess *m_process = nullptr;
  QString m_output;
  // Added since the last batch
  QString m_pending;
  QTimer *m_batch = nullptr;
  ConsoleLines *m_lines = nullptr;
};

#endif // SHELLRUNNER_H
