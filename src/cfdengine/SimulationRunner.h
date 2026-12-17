#ifndef SIMULATIONRUNNER_H
#define SIMULATIONRUNNER_H

#include "SolverLogParser.h"
#include "solvers/StepPipeline.h"

#include <QObject>

#include <limits>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

class FoamJobRunner;
class History;
class Operation;
class ProjectManager;
struct CaseSetup;

/**
 * SimulationRunner — writes the solver's case into the project's case, and runs it: the
 * step pipeline (setFields, potentialFoam, the solver), one step at a time through
 * FoamJobRunner, with the solver's output parsed for its residuals as it runs.
 *
 * Writing generates with the fork of the installation in use, refuses a case with
 * errors, and asks before replacing a file edited outside STORM (as meshing does);
 * meshing's placeholder dictionaries count as STORM's. Each written file's hash is
 * recorded. Writing is an operation of the undo history, and so is a run, whose undoing
 * deletes the solution after asking.
 *
 * Runs are serial: parallel solver runs from the UI come later.
 */
class SimulationRunner : public QObject {
  Q_OBJECT
  // idle, running, converged, completed, stopped, or failed
  Q_PROPERTY(QString state READ state NOTIFY stateChanged)
  Q_PROPERTY(QString message READ message NOTIFY stateChanged)
  Q_PROPERTY(bool running READ isRunning NOTIFY stateChanged)
  // Why the case cannot run now; empty if it can
  Q_PROPERTY(QString blockedReason READ blockedReason NOTIFY stateChanged)
  // {id, stage, command, state: pending, done, stale, running, failed}
  Q_PROPERTY(QVariantList steps READ steps NOTIFY stateChanged)
  Q_PROPERTY(bool hasResults READ hasResults NOTIFY stateChanged)
  Q_PROPERTY(QStringList residualFields READ residualFields NOTIFY residualsChanged)
  Q_PROPERTY(QVariantMap latestResiduals READ latestResiduals NOTIFY residualsChanged)
  Q_PROPERTY(double currentTime READ currentTime NOTIFY residualsChanged)
  Q_PROPERTY(double courantMax READ courantMax NOTIFY residualsChanged)
  Q_PROPERTY(double interfaceCourantMax READ interfaceCourantMax NOTIFY residualsChanged)
  // Why the case's files do not follow the settings now (errors, or files edited outside
  // STORM); empty when they do
  Q_PROPERTY(QString caseStatus READ caseStatus NOTIFY caseStatusChanged)
  // Changes with each residual read, for the plot to repaint
  Q_PROPERTY(int revision READ revision NOTIFY residualsChanged)

public:
  SimulationRunner(ProjectManager *project, FoamJobRunner *runner, History *history, QObject *parent = nullptr);
  ~SimulationRunner() override;

  QString state() const { return m_state; }
  QString message() const { return m_message; }
  bool isRunning() const { return m_state == QLatin1String("running"); }
  QString blockedReason() const;
  QVariantList steps() const;
  bool hasResults() const;
  QStringList residualFields() const { return m_parser.fields(); }
  QVariantMap latestResiduals() const;
  double currentTime() const { return m_parser.time(); }
  double courantMax() const { return m_parser.courantMax(); }
  double interfaceCourantMax() const { return m_parser.interfaceCourantMax(); }
  int revision() const { return m_revision; }
  QString caseStatus() const { return m_caseStatus; }
  // Writes the files that changed shortly after each save of the project, quietly
  void setAutoSync(bool enabled);
  const SolverLogParser &parser() const { return m_parser; }

  // Writes the case's dictionaries and fields; false if it has errors, or a file was
  // edited outside STORM and overwrite is false (overwriteConfirmationRequired)
  Q_INVOKABLE bool writeCase(bool overwrite = false);
  // Writes the case if needed, then runs its steps. From the start, earlier results are
  // deleted first (the UI asks); continuing runs the solver from its latest time.
  Q_INVOKABLE void run(bool fromLatest = false);
  // After the user confirmed replacing edited files: writes, and runs if that was asked
  Q_INVOKABLE void confirmOverwrite();
  Q_INVOKABLE void stop();
  // Writes the case and runs only what sets the starting fields (patch types, setFields,
  // potentialFoam), serially, so 0/ holds them to look at; initialized follows
  Q_INVOKABLE void initialize();
  // Runs controlDict's function objects (pressure in Pa, slices) on the saved times
  Q_INVOKABLE void postProcess();
  // (time, residual) points of a field, for QML
  Q_INVOKABLE QVariantList residualSeries(const QString &field) const;

signals:
  void stateChanged();
  void residualsChanged();
  void overwriteConfirmationRequired(const QString &file, const QString &change);
  void errorOccurred(const QString &message);
  // A run wrote new time directories
  void resultsChanged();
  void caseStatusChanged();
  // initialize() has set the starting fields in 0/
  void initialized();
  // Parameters edited in system/caseParameters outside STORM were taken into the project
  void parametersAdopted(const QStringList &changes);

private:
  // controlDict starts from the latest time, so Continue, and a run outside STORM, go on
  // from the last solution written; a run from the start deletes the times first
  bool write(bool overwrite, bool sync = false);
  // The residuals earlier runs wrote, up to upTo, for the plot to go on from
  void loadResidualHistory(double upTo = std::numeric_limits<double>::infinity());
  void syncCase();
  // Takes system/caseParameters into the project where it was edited outside STORM; true
  // when every line of it was read, so writing it again loses nothing
  bool adoptEditedParameters();
  void setCaseStatus(const QString &status);
  StepPipeline pipeline(const CaseSetup &setup) const;
  void setState(const QString &state, const QString &message = {});
  void startNext();
  void onJobStateChanged();
  // The current step has ended well: recorded, and the next one started
  void completeStep();

  void removeResults();
  // initialize() is under way
  bool m_initializing = false;
  void endOperation(bool succeeded);

  ProjectManager *m_project;
  FoamJobRunner *m_runner;
  History *m_history;
  QString m_state = QStringLiteral("idle");
  QString m_message;
  SolverLogParser m_parser;
  int m_revision = 0;
  // The steps left to run, and the one running
  QVector<PipelineStep> m_queue;
  PipelineStep m_current;
  bool m_ownsJob = false;
  // A run waiting for the user to confirm overwriting: -1 none, 0 from the start, 1 continuing
  int m_pendingRun = -1;
  bool m_continuing = false;
  Operation *m_operation = nullptr;
  QTimer m_syncTimer;
  bool m_autoSync = false;
  // A sync put off while another job (meshing) ran, done once it ends
  bool m_syncWaiting = false;
  QString m_caseStatus;
  bool m_operationChanged = false;
};

#endif // !SIMULATIONRUNNER_H
