#include "WriteSettings.h"
#include "SimulationRunner.h"

#include "InitializationSurfaces.h"

#include "CaseWriter.h"
#include "DictRenderer.h"
#include "FoamJobRunner.h"
#include "ParameterFile.h"
#include "ResidualHistory.h"
#include "../Logger.h"
#include "../ProjectManager.h"
#include "history/History.h"
#include "history/Operations.h"
#include "solvers/ForkAdapter.h"
#include "solvers/ICaseLayout.h"
#include "solvers/ParameterReferences.h"
#include "solvers/SolverRegistry.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

namespace {

// A time directory a run wrote: a number other than 0
bool isResultTime(const QString &name) {
  static const QRegularExpression time(QStringLiteral("^[0-9][0-9.eE+-]*$"));
  bool number = false;
  const double value = name.toDouble(&number);
  return number && time.match(name).hasMatch() && value != 0;
}

QStringList resultDirectories(const QString &directory) {
  QStringList list;
  for (const QString &name : QDir(directory).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    if (isResultTime(name))
      list << name;
  }
  return list;
}

QString stateName(StepState state) {
  switch (state) {
  case StepState::Done: return QStringLiteral("done");
  case StepState::Stale: return QStringLiteral("stale");
  case StepState::Pending: break;
  }
  return QStringLiteral("pending");
}

} // namespace

SimulationRunner::SimulationRunner(ProjectManager *project, FoamJobRunner *runner, History *history, QObject *parent)
    : QObject(parent), m_project(project), m_runner(runner), m_history(history) {
  connect(m_runner, &FoamJobRunner::stateChanged, this, &SimulationRunner::onJobStateChanged);
  connect(m_runner, &FoamJobRunner::outputReceived, this, [this](const QString &text) {
    if (m_ownsJob && m_current.stage == QLatin1String("solve") && m_parser.feed(text)) {
      ++m_revision;
      emit residualsChanged();
    }
  });
  // A project opens with its last runs' residuals
  connect(m_project, &ProjectManager::projectOpened, this, [this] {
    setState(QStringLiteral("idle"));
    loadResidualHistory();
  });
  // The steps' states follow the settings
  connect(m_project, &ProjectManager::isModifiedChanged, this, &SimulationRunner::stateChanged);
  connect(m_project, &ProjectManager::projectSaved, this, &SimulationRunner::stateChanged);
  connect(m_project, &ProjectManager::solverChanged, this, &SimulationRunner::stateChanged);
  connect(this, &SimulationRunner::errorOccurred, this, [](const QString &message) { Logger::error(message); });
  // The case follows the settings: each save of the project (a boundary condition, a
  // scheme) writes the files that changed, shortly after
  m_syncTimer.setSingleShot(true);
  m_syncTimer.setInterval(300);
  connect(&m_syncTimer, &QTimer::timeout, this, &SimulationRunner::syncCase);
  connect(m_project, &ProjectManager::projectSaved, this, [this] {
    if (m_autoSync)
      m_syncTimer.start();
  });
  connect(m_runner, &FoamJobRunner::stateChanged, this, [this] {
    if (m_syncWaiting && !m_runner->isRunning()) {
      m_syncWaiting = false;
      m_syncTimer.start();
    }
  });
}

SimulationRunner::~SimulationRunner() = default;

void SimulationRunner::setState(const QString &state, const QString &message) {
  m_state = state;
  m_message = message;
  emit stateChanged();
}

QString SimulationRunner::blockedReason() const {
  if (!m_project->hasCase())
    return tr("Open a project with an OpenFOAM case first.");
  if (m_project->solver().isEmpty())
    return tr("Choose a solver in the Physics tab first.");
  const QDir caseDirectory(m_project->caseDirectory());
  if (!caseDirectory.exists(QStringLiteral("constant/polyMesh/boundary")) &&
      !caseDirectory.exists(QStringLiteral("processor0/constant/polyMesh/boundary")))
    return tr("The case has no mesh yet: generate or import one in the Meshing tab.");
  if (m_runner->isRunning() && !m_ownsJob)
    return tr("Another OpenFOAM job is running.");
  return {};
}

bool SimulationRunner::hasResults() const {
  return m_project->hasCase() && !resultDirectories(m_project->caseDirectory()).isEmpty();
}

void SimulationRunner::loadResidualHistory(double upTo) {
  if (m_project->hasCase()) {
    const ResidualHistory::Series history = ResidualHistory::read(m_project->caseDirectory(), upTo);
    // The order the plot already has, so each field keeps its colour; the file's for the rest
    QStringList order;
    for (const QString &field : m_parser.fields()) {
      if (history.points.contains(field))
        order << field;
    }
    for (const QString &field : history.order) {
      if (!order.contains(field))
        order << field;
    }
    m_parser.setHistory(history.points, order);
  } else {
    m_parser.reset();
  }
  ++m_revision;
  emit residualsChanged();
}

QVariantMap SimulationRunner::latestResiduals() const {
  QVariantMap map;
  const QMap<QString, double> latest = m_parser.latest();
  for (auto it = latest.cbegin(); it != latest.cend(); ++it)
    map.insert(it.key(), it.value());
  return map;
}

QVariantList SimulationRunner::residualSeries(const QString &field) const {
  QVariantList list;
  for (const QPointF &point : m_parser.series(field))
    list.append(QVariantMap{{QStringLiteral("x"), point.x()}, {QStringLiteral("y"), point.y()}});
  return list;
}

StepPipeline SimulationRunner::pipeline(const CaseSetup &setup) const {
  // The steps of the fork in use once known; ESI's until then, without blocking
  static const auto esi = IForkAdapter::create(FoamEnvironment::Variant::Esi);
  SolverRegistry registry;
  const auto solver = registry.createSolver(m_project->solver(), *esi);
  return solver ? solver->pipeline(solver->interpret(setup)) : StepPipeline();
}

QVariantList SimulationRunner::steps() const {
  if (m_project->solver().isEmpty())
    return {};
  const CaseSetup &setup = m_project->caseModel().setup;
  const StepPipeline steps = pipeline(setup);
  const QMap<QString, StepState> states = steps.states(setup.pipeline);
  QVariantList list;
  for (const PipelineStep &step : steps.steps()) {
    if (step.stage == QLatin1String("mesh"))
      continue;
    QString state = stateName(states.value(step.id));
    if (m_ownsJob && step.id == m_current.id)
      state = QStringLiteral("running");
    else if (m_state == QLatin1String("failed") && step.id == m_current.id)
      state = QStringLiteral("failed");
    // A patch's type reads better as what it does, and the copy of 0.orig is no program
    const QString label = step.command.restoresInitialFields() ? tr("Copy 0.orig to 0, the starting fields as written")
                          : step.stage == QLatin1String("patches")
                              ? tr("Set %1's type to %2").arg(step.id.section(QLatin1Char(':'), 1), step.command.arguments.value(4))
                              : (QStringList{step.command.program} + step.command.arguments).join(QLatin1Char(' '));
    list.append(QVariantMap{{QStringLiteral("id"), step.id},
                            {QStringLiteral("label"), label},
                            {QStringLiteral("stage"), step.stage},
                            {QStringLiteral("command"), (QStringList{step.command.program} + step.command.arguments).join(QLatin1Char(' '))},
                            {QStringLiteral("state"), state}});
  }
  return list;
}

bool SimulationRunner::writeCase(bool overwrite) {
  if (isRunning())
    return false;
  return write(overwrite);
}

void SimulationRunner::setCaseStatus(const QString &status) {
  if (status == m_caseStatus)
    return;
  m_caseStatus = status;
  emit caseStatusChanged();
}

bool SimulationRunner::adoptEditedParameters() {
  QStringList changes;
  const bool read = ParameterFile::adoptEdits(*m_project, &changes);
  if (!changes.isEmpty())
    emit parametersAdopted(changes);
  return read;
}

void SimulationRunner::setAutoSync(bool enabled) {
  m_autoSync = enabled;
  if (enabled)
    m_syncTimer.start();
}

void SimulationRunner::syncCase() {
  if (!m_autoSync || !m_project->hasCase() || m_project->solver().isEmpty())
    return;
  // Meshing's jobs save the project as they go (a new example's mesh, say): the case
  // follows once the last of them ends
  if (m_runner->isRunning() && !isRunning()) {
    m_syncWaiting = true;
    return;
  }
  if (isRunning())
    return;
  write(false, true);
}

bool SimulationRunner::write(bool overwrite, bool sync) {
  // Kept in step with the settings: refused quietly, with the reason in caseStatus
  const auto refuse = [&](const QString &message) {
    if (sync)
      setCaseStatus(message);
    else
      emit errorOccurred(message);
    return false;
  };
  if (!m_project->hasCase() || m_project->solver().isEmpty())
    return refuse(tr("Choose a solver for a project with a case first."));
  const FoamEnvironment *environment = m_runner->environment();
  if (!environment)
    return refuse(tr("No usable OpenFOAM installation: see Preferences."));
  const auto adapter = IForkAdapter::create(environment->variant(), environment->version());
  SolverRegistry registry;
  registry.setForkAdapter(adapter.get());
  const auto solver = registry.createSolver(m_project->solver(), *adapter);
  if (!solver)
    return refuse(tr("%1 cannot run on this OpenFOAM.").arg(m_project->solver()));
  // Parameters edited in the case outside STORM are the project's from now on
  const bool parametersRead = adoptEditedParameters();
  const CaseSetup &setup = m_project->caseModel().setup;
  DictBuilder builder;
  const EffectiveCase effective = solver->interpret(setup);
  QList<Issue> issues = solver->generate(effective, builder);
  // The project's STLs the selectors read: present, closed, the outside point outside
  issues += InitializationSurfaces::check(effective, m_project->projectDirectory());
  if (hasErrors(issues)) {
    QStringList errors;
    for (const Issue &issue : issues) {
      if (issue.severity == Issue::Severity::Error)
        errors << issue.message;
    }
    return refuse(tr("The case cannot be written yet:\n%1").arg(errors.join(QLatin1Char('\n'))));
  }

  // What would replace a file edited outside STORM; meshing's placeholders are STORM's
  const QString caseDirectory = m_project->caseDirectory();
  // controlDict's names the solver the project had when meshing wrote it
  // with the write settings or, as older ones were, without
  const QString writeEntries = WriteSettings::controlDictLines(WriteSettings::lookupIn(m_project->caseModel().setup.values));
  const QMultiMap<QString, QByteArray> placeholders = {
      {QStringLiteral("system/controlDict"), renderDefaultControlDict(m_project->solver())},
      {QStringLiteral("system/controlDict"), renderDefaultControlDict(QStringLiteral("simpleFoam"))},
      {QStringLiteral("system/controlDict"), renderDefaultControlDict(QString())},
      {QStringLiteral("system/controlDict"), renderDefaultControlDict(m_project->solver(), writeEntries)},
      {QStringLiteral("system/controlDict"), renderDefaultControlDict(QStringLiteral("simpleFoam"), writeEntries)},
      {QStringLiteral("system/controlDict"), renderDefaultControlDict(QString(), writeEntries)},
      {QStringLiteral("system/fvSchemes"), renderDefaultFvSchemes()},
      {QStringLiteral("system/fvSolution"), renderDefaultFvSolution()}};
  QStringList conflicts;
  QStringList changes;
  QMap<QString, QByteArray> contents;
  // Settings given by an expression of parameters refer to them, and the parameters are a
  // file of their own
  const Expression::Syntax syntax = ParameterReferences::syntaxFor(*adapter);
  QMap<QString, QByteArray> texts = ParameterReferences::render(*solver, setup, builder, syntax);
  if (ParameterReferences::any(setup))
    texts.insert(ParameterReferences::kFile, ParameterReferences::parametersFile(setup, syntax));
  for (auto text = texts.cbegin(); text != texts.cend(); ++text) {
    const QString &path = text.key();
    const QByteArray &rendered = text.value();
    // Only what changed is written
    QFile onDisk(QDir(caseDirectory).filePath(path));
    const bool unchanged = onDisk.open(QIODevice::ReadOnly) && onDisk.readAll() == rendered;
    // A starting field kept in 0.orig, where a run rewrites 0: 0 is the run's working copy,
    // which each run replaces from 0.orig, so it follows a changed field, or one it lacks,
    // without asking; a field setFields changed there and the settings did not stays
    const QString working = CaseFile::workingField(path);
    if (working != path && (!unchanged || !QFile::exists(QDir(caseDirectory).filePath(working))))
      contents.insert(working, rendered);
    if (unchanged)
      continue;
    contents.insert(path, rendered);
    // Taken into the project whole, so STORM's writing it is that edit
    if (path == ParameterReferences::kFile && parametersRead)
      continue;
    const QString change =
        overwriteConflict(caseDirectory, path, contents.value(path), m_project->caseModel().generatedFiles.value(path));
    if (change.isEmpty())
      continue;
    // From FoamFile on: the comment above it has changed between versions
    const auto body = [](const QByteArray &text) { return text.mid(qMax(0, int(text.indexOf("FoamFile")))); };
    QFile existing(QDir(caseDirectory).filePath(path));
    const QByteArray current = existing.open(QIODevice::ReadOnly) ? body(existing.readAll()) : QByteArray();
    bool placeholder = false;
    for (const QByteArray &candidate : placeholders.values(path))
      placeholder = placeholder || body(candidate) == current;
    if (!placeholder) {
      conflicts << path;
      changes << QStringLiteral("── %1\n%2").arg(path, change);
    }
  }
  // Sources and rotating zones the settings no longer have: the solver reads these files
  // whenever they are there, so one left behind would still heat or turn. One edited
  // outside STORM is asked about, as a replaced file is
  QStringList removed;
  const QStringList optionalFiles = {QStringLiteral("fvOptions"), QStringLiteral("fvModels"), QStringLiteral("MRFProperties")};
  const QMap<QString, QString> generated = m_project->caseModel().generatedFiles;
  for (auto file = generated.cbegin(); file != generated.cend(); ++file) {
    if (texts.contains(file.key()) || !optionalFiles.contains(file.key().section(QLatin1Char('/'), -1)))
      continue;
    QFile onDisk(QDir(caseDirectory).filePath(file.key()));
    if (onDisk.open(QIODevice::ReadOnly) && contentHash(onDisk.readAll()) != file.value()) {
      conflicts << file.key();
      changes << tr("── %1\nThe settings no longer have what it holds: it would be deleted.").arg(file.key());
    }
    removed << file.key();
  }
  if (!conflicts.isEmpty() && !overwrite) {
    if (sync) {
      setCaseStatus(tr("Not updated: %1 changed outside STORM. Write Case Only replaces them, after asking.")
                        .arg(conflicts.join(QStringLiteral(", "))));
      return false;
    }
    emit overwriteConfirmationRequired(conflicts.join(QStringLiteral(", ")), changes.join(QStringLiteral("\n")));
    return false;
  }
  setCaseStatus({});
  // The STLs the selectors read, copied into the case where they differ
  QString copyError;
  if (!InitializationSurfaces::copy(effective, m_project->projectDirectory(), caseDirectory, &copyError))
    return refuse(copyError);
  if (contents.isEmpty() && removed.isEmpty())
    return true;

  QJsonArray files;
  for (auto it = contents.cbegin(); it != contents.cend(); ++it)
    files.append(it.key());
  for (const QString &path : removed)
    files.append(path);
  const auto action = [&] {
    QString error;
    for (auto it = contents.cbegin(); it != contents.cend(); ++it) {
      if (!writeCaseFile(caseDirectory, it.key(), it.value(), &error)) {
        emit errorOccurred(error);
        return false;
      }
      m_project->recordGeneratedFile(it.key(), contentHash(it.value()));
    }
    for (const QString &path : removed) {
      QFile file(QDir(caseDirectory).filePath(path));
      if (file.exists() && !file.remove()) {
        emit errorOccurred(tr("Could not delete %1: %2").arg(path, file.errorString()));
        return false;
      }
      m_project->recordGeneratedFile(path, {});
    }
    return m_project->saveProject();
  };
  // Following the settings is not an operation of its own; writing on request is
  auto operation = std::make_unique<WriteCaseOperation>(QJsonObject{{QStringLiteral("files"), files}});
  const bool written = m_history && !sync ? m_history->run(std::move(operation), action) : action();
  if (written)
    Logger::info(sync ? tr("Updated the case: %1").arg(QJsonDocument(files).toJson(QJsonDocument::Compact).constData())
                      : tr("Wrote the %1 case: %2 files").arg(m_project->solver()).arg(files.size()));
  emit stateChanged();
  return written;
}

void SimulationRunner::run(bool fromLatest) {
  if (isRunning())
    return;
  if (const QString reason = blockedReason(); !reason.isEmpty()) {
    emit errorOccurred(reason);
    return;
  }
  m_pendingRun = fromLatest ? 1 : 0;
  if (!write(false))
    return;
  m_pendingRun = -1;
  m_continuing = fromLatest && hasResults();

  const StepPipeline steps = pipeline(m_project->caseModel().setup);
  m_queue.clear();
  // A mesh STORM split into its regions as it made it (constant/<region>/polyMesh) is not
  // split again: that would map 0/ into the regions over the fields just written
  const QDir caseDirectory(m_project->caseDirectory());
  const auto alreadySplit = [&caseDirectory, this] {
    const CaseSetup &setup = m_project->caseModel().setup;
    if (setup.tree.regions.size() < 2)
      return false;
    for (const RegionScope &region : setup.tree.regions) {
      if (!caseDirectory.exists(QStringLiteral("constant/%1/polyMesh/owner").arg(region.name)) &&
          !caseDirectory.exists(QStringLiteral("processor0/constant/%1/polyMesh/owner").arg(region.name)))
        return false;
    }
    return true;
  }();
  for (const PipelineStep &step : steps.steps()) {
    // Continuing runs the solver alone, and reconstructs a parallel run's times after it
    if (step.stage == QLatin1String("mesh") ||
        (m_continuing && step.stage != QLatin1String("solve") && step.stage != QLatin1String("post")))
      continue;
    // Done already, by meshing: recorded so, as a step never done would leave every step
    // after it stale
    if (alreadySplit && step.command.program == QLatin1String("splitMeshRegions")) {
      CaseSetup setup = m_project->caseModel().setup;
      steps.markDone(step.id, setup.pipeline);
      m_project->setSetup(setup);
      continue;
    }
    m_queue.append(step);
  }
  if (m_continuing) {
    // The plot goes on from the runs before, up to the time this one starts from
    double latest = 0;
    for (const QString &time : resultDirectories(m_project->caseDirectory()))
      latest = qMax(latest, time.toDouble());
    loadResidualHistory(latest);
  } else {
    removeResults();
    m_parser.reset();
    ++m_revision;
    emit residualsChanged();
  }
  m_operationChanged = false;
  m_operation = m_history ? m_history->begin(std::make_unique<SolveOperation>()) : nullptr;
  setState(QStringLiteral("running"), tr("Starting"));
  startNext();
}

void SimulationRunner::initialize() {
  if (isRunning())
    return;
  if (const QString reason = blockedReason(); !reason.isEmpty()) {
    emit errorOccurred(reason);
    return;
  }
  if (!write(false))
    return;
  // What comes before decomposing: the patches' types, zones, and the starting fields
  static const QStringList kBefore = {QStringLiteral("patches"), QStringLiteral("zones"), QStringLiteral("regions"),
                                      QStringLiteral("init")};
  m_queue.clear();
  // Held: steps() is a reference into it
  const StepPipeline steps = pipeline(m_project->caseModel().setup);
  for (const PipelineStep &step : steps.steps()) {
    if (kBefore.contains(step.stage) && step.command.program != QLatin1String("splitMeshRegions"))
      m_queue.append(step);
  }
  // controlDict starts from the latest time, which setFields is kept from (-time 0) but
  // potentialFoam, which has no such option, is not: it would write over the results
  if (hasResults()) {
    for (const PipelineStep &step : std::as_const(m_queue)) {
      if (step.command.program == QLatin1String("potentialFoam")) {
        m_queue.clear();
        emit errorOccurred(tr("Preview Starting Fields runs potentialFoam, which would write over the results' latest "
                              "time. Run from the start instead: it deletes the results first."));
        return;
      }
    }
  }
  if (m_queue.isEmpty()) {
    emit initialized();
    return;
  }
  m_initializing = true;
  m_operation = nullptr;
  setState(QStringLiteral("running"), tr("Setting the starting fields"));
  startNext();
}

void SimulationRunner::postProcess() {
  if (isRunning() || !hasResults())
    return;
  if (const QString reason = blockedReason(); !reason.isEmpty()) {
    emit errorOccurred(reason);
    return;
  }
  // The results' own start: the function objects as set now, on every time saved
  if (!write(false))
    return;
  const FoamEnvironment *environment = m_runner->environment();
  SolverRegistry registry;
  const SolverDefinition *definition = registry.definition(m_project->solver());
  if (!environment || !definition)
    return;
  const auto adapter = IForkAdapter::create(environment->variant(), environment->version());
  m_queue = {PipelineStep{QStringLiteral("postProcess"), QStringLiteral("post"), adapter->postProcessCommand(*definition), {}, {}}};
  m_operation = nullptr;
  setState(QStringLiteral("running"), tr("Post-processing the saved times"));
  startNext();
}

void SimulationRunner::confirmOverwrite() {
  const int pending = m_pendingRun;
  if (!write(true))
    return;
  if (pending >= 0)
    run(pending == 1);
}

void SimulationRunner::stop() {
  if (m_ownsJob)
    m_runner->cancel();
  m_queue.clear();
}

void SimulationRunner::removeResults() {
  const QDir caseDirectory(m_project->caseDirectory());
  QStringList directories{caseDirectory.path()};
  for (const QString &processor : caseDirectory.entryList({QStringLiteral("processor*")}, QDir::Dirs | QDir::NoDotAndDotDot))
    directories << caseDirectory.filePath(processor);
  for (const QString &directory : directories) {
    for (const QString &time : resultDirectories(directory))
      QDir(QDir(directory).filePath(time)).removeRecursively();
  }
  QDir(caseDirectory.filePath(QStringLiteral("postProcessing"))).removeRecursively();
  emit resultsChanged();
}

void SimulationRunner::startNext() {
  if (m_queue.isEmpty())
    return;
  m_current = m_queue.takeFirst();
  if (m_current.command.restoresInitialFields()) {
    // Not an OpenFOAM program: 0 as STORM wrote it, replaced from 0.orig
    setState(QStringLiteral("running"), tr("Copying 0.orig to 0"));
    QString error;
    if (!::restoreInitialFields(m_project->caseDirectory(), &error)) {
      m_queue.clear();
      endOperation(false);
      setState(QStringLiteral("failed"), error);
      emit errorOccurred(error);
      return;
    }
    if (m_history)
      m_history->recordBuiltin(m_current.command.program, m_project->caseDirectory());
    completeStep();
    return;
  }
  m_ownsJob = true;
  setState(QStringLiteral("running"), tr("Running %1").arg(m_current.command.program));
  // The solver of a decomposed case runs on every process, with MPI
  const int processors =
      m_current.command.parallelizable && m_current.command.arguments.contains(QLatin1String("-parallel"))
          ? qMax(1, m_project->caseModel().setup.values.value(QStringLiteral("case/run/processors")).toInt())
          : 1;
  if (!m_runner->run(m_current.command.program, m_current.command.arguments, m_project->caseDirectory(), processors)) {
    m_ownsJob = false;
    m_queue.clear();
    endOperation(false);
    setState(QStringLiteral("failed"), tr("Could not start %1.").arg(m_current.command.program));
  }
}

void SimulationRunner::endOperation(bool succeeded) {
  if (m_history && m_operation)
    m_history->end(m_operation, succeeded, succeeded || m_operationChanged);
  m_operation = nullptr;
}

void SimulationRunner::onJobStateChanged() {
  if (!m_ownsJob || m_runner->isRunning())
    return;
  m_ownsJob = false;
  const FoamJobRunner::State state = m_runner->state();
  const bool solve = m_current.stage == QLatin1String("solve");
  if (state == FoamJobRunner::State::Completed) {
    completeStep();
    return;
  }
  m_queue.clear();
  m_initializing = false;
  if (solve)
    emit resultsChanged();
  endOperation(false);
  if (state == FoamJobRunner::State::Cancelled) {
    setState(QStringLiteral("stopped"), tr("Stopped at %1. Continue runs on from the latest time written.").arg(m_parser.time()));
    return;
  }
  const QString reason = !m_parser.fatal().isEmpty() ? m_parser.fatal() : m_runner->errorString();
  setState(QStringLiteral("failed"), tr("%1 failed: %2\nSee the Console or the log: %3")
                                         .arg(m_current.command.program, reason, m_runner->logFilePath()));
  emit errorOccurred(m_message);
}

void SimulationRunner::completeStep() {
  const bool solve = m_current.stage == QLatin1String("solve");
  {
    m_operationChanged = true;
    CaseSetup setup = m_project->caseModel().setup;
    // A step that sets fields (setFields, potentialFoam) rewrites 0, STORM's working copy
    // of 0.orig, and so does the copy itself: what is there now is STORM's, not an edit
    const QDir caseDirectory(m_project->caseDirectory());
    if (!solve) {
      for (const QString &input : m_current.inputFiles) {
        const QString working = CaseFile::workingField(input);
        QFile file(caseDirectory.filePath(working));
        if (working != input && file.open(QIODevice::ReadOnly))
          m_project->recordGeneratedFile(working, contentHash(file.readAll()));
      }
    }
    pipeline(setup).markDone(m_current.id, setup.pipeline);
    m_project->setSetup(setup);
    m_project->saveProject();
    if (!m_queue.isEmpty()) {
      QMetaObject::invokeMethod(this, &SimulationRunner::startNext, Qt::QueuedConnection);
      emit stateChanged();
      return;
    }
    endOperation(true);
    emit resultsChanged();
    if (m_initializing) {
      m_initializing = false;
      setState(QStringLiteral("completed"), tr("The starting fields are set: time 0 holds them."));
      emit initialized();
      return;
    }
    if (m_current.id == QLatin1String("postProcess"))
      setState(QStringLiteral("completed"), tr("Post-processed the saved times."));
    else if (m_parser.converged())
      setState(QStringLiteral("converged"),
               tr("The residuals fell below their criteria after %1 iterations.")
                   .arg(m_parser.totalSteps()));
    else
      setState(QStringLiteral("completed"), tr("Ran to the end time, %1.").arg(m_parser.time()));
    Logger::info(tr("%1 finished: %2").arg(m_project->solver(), m_message));
  }
}
