#ifndef SHELLRUNNER_H
#define SHELLRUNNER_H

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

#include <memory>

class FoamEnvironment;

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

  /** Set the OpenFOAM installation (etc/bashrc or its directory) that runFoam
   *  uses. Its environment is captured on the next runFoam. */
  void setFoamBashrc(const QString &path);

  /** Start an OpenFOAM program directly, in the installation's environment.
   *  processors > 1 runs it under mpirun. Output and running state behave as
   *  for run(). */
  Q_INVOKABLE void runFoam(const QString &program,
                           const QStringList &arguments = {},
                           int processors = 1);

  /** Stop the running process: OpenFOAM programs get SIGTERM so mpirun can end
   *  its ranks, shell commands are killed immediately. */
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
  void endRunningProcess();

  QProcess *m_process = nullptr;
  QString m_output;
  QString m_foamBashrc;
  std::unique_ptr<FoamEnvironment> m_foam;  // created by the first runFoam
  bool m_runningFoam = false;
};

#endif // SHELLRUNNER_H
