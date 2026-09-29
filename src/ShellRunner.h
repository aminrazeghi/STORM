#ifndef SHELLRUNNER_H
#define SHELLRUNNER_H

#include <QObject>
#include <QProcess>
#include <QString>

/**
 * ShellRunner — runs shell commands asynchronously and streams stdout/stderr
 * to QML via the `output` property. Register as a QML singleton.
 *
 * Usage from QML:
 *   ShellRunner.run("ls -la /tmp")
 *   TextArea { text: ShellRunner.output }
 */
class ShellRunner : public QObject {
  Q_OBJECT

  Q_PROPERTY(QString output READ output NOTIFY outputChanged)
  Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)

public:
  explicit ShellRunner(QObject *parent = nullptr);
  ~ShellRunner() override;

  QString output() const;
  bool isRunning() const;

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
  void runningChanged();

private slots:
  void onReadyReadStdout();
  void onReadyReadStderr();
  void onFinished(int exitCode, QProcess::ExitStatus status);

private:
  void appendText(const QString &text);

  QProcess *m_process = nullptr;
  QString m_output;
};

#endif // SHELLRUNNER_H
