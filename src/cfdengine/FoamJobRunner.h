#ifndef FOAMJOBRUNNER_H
#define FOAMJOBRUNNER_H

#include "FoamEnvironment.h"

#include <QFile>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

#include <memory>

class QTimer;

/**
 * FoamJobRunner — runs one OpenFOAM program at a time in the configured
 * installation's environment, with explicit states, cancellation, and a log
 * file in the case's logs/ directory.
 *
 * Usage from QML:
 *   FoamJobRunner.run("blockMesh", [], ProjectManager.caseDirectory)
 */
class FoamJobRunner : public QObject {
  Q_OBJECT

  Q_PROPERTY(State state READ state NOTIFY stateChanged)
  Q_PROPERTY(bool running READ isRunning NOTIFY stateChanged)
  Q_PROPERTY(int exitCode READ exitCode NOTIFY stateChanged)
  Q_PROPERTY(QString errorString READ errorString NOTIFY stateChanged)
  Q_PROPERTY(QString logFilePath READ logFilePath NOTIFY stateChanged)

public:
  enum class State { Idle, Running, Completed, Failed, Cancelled };
  Q_ENUM(State)

  explicit FoamJobRunner(QObject *parent = nullptr);
  ~FoamJobRunner() override;

  State state() const { return m_state; }
  bool isRunning() const { return m_state == State::Running; }
  int exitCode() const { return m_exitCode; }
  QString errorString() const { return m_errorString; }
  QString logFilePath() const { return m_logFilePath; }

  /** Set the OpenFOAM installation (etc/bashrc or its directory). Its
   *  environment is captured, blocking, on the next run. */
  void setFoamBashrc(const QString &path);

  /** Start program in workingDirectory, or the app's directory if empty, which
   *  also means no log file. Refused while a job is running, so a solver is
   *  never ended by accident. Returns whether the job was accepted. */
  Q_INVOKABLE bool run(const QString &program, const QStringList &arguments = {},
                       const QString &workingDirectory = {}, int processors = 1);

  /** The installation jobs run in, its environment captured if it was not yet (which
   *  blocks briefly); nullptr if it cannot be used. */
  const FoamEnvironment *environment();

  /** Ask the running job to stop; it is killed if it has not after a few seconds. */
  Q_INVOKABLE void cancel();

signals:
  void stateChanged();
  /** Text for the Console: the job's output, and its header and status lines. */
  void outputReceived(const QString &text);
  /** A program has started, in OpenFOAM foamVersion: what the undo history records,
   *  and Export for HPC writes into Allrun. */
  void started(const QString &program, const QStringList &arguments, const QString &workingDirectory, int processors,
               const QString &foamVersion);

private:
  void onReadyRead();
  void onErrorOccurred(QProcess::ProcessError error);
  void onFinished(int exitCode, QProcess::ExitStatus status);
  QString crashMessage() const;
  void emitOutput(const QString &text);
  void finish(State state, const QString &status, const QString &error = {});
  bool openLogFile(const QString &workingDirectory, const QString &program);

  QProcess *m_process = nullptr;
  QTimer *m_killTimer = nullptr;
  QFile m_logFile;
  QString m_foamBashrc;
  std::unique_ptr<FoamEnvironment> m_foam; // created by the first run

  State m_state = State::Idle;
  int m_exitCode = 0;
  QString m_errorString;
  QString m_logFilePath;
  QString m_program;
  bool m_cancelRequested = false;
  bool m_wroteOutput = false; // whether the program printed anything
  int m_processors = 1;
};

#endif // !FOAMJOBRUNNER_H
