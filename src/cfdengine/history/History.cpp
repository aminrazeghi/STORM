#include "History.h"
#include "ProjectExport.h"
#include "ZipArchive.h"

#include "cfdengine/FoamJobRunner.h"
#include "Logger.h"
#include "ProjectManager.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>

namespace {

const QString kHistoryDirectory = QStringLiteral(".ryujin/history");
const QString kIndexFile = QStringLiteral("history.json");
const QString kFilesDirectory = QStringLiteral("files");

QString snapshotName(int sequence) { return QStringLiteral("%1").arg(sequence, 4, 10, QLatin1Char('0')); }

} // namespace

History::History(ProjectManager *project, FoamJobRunner *runner, QObject *parent)
    : QObject(parent), m_project(project), m_runner(runner) {
  connect(m_project, &ProjectManager::projectOpened, this, &History::load);
  connect(m_project, &ProjectManager::filePathChanged, this, &History::load);
  if (m_runner)
    connect(m_runner, &FoamJobRunner::started, this, &History::record);
  connect(this, &History::errorOccurred, this, [](const QString &message) { Logger::error(message); });
  load();
}

History::~History() = default;

QString History::directory() const {
  const QString project = m_project->projectDirectory();
  return project.isEmpty() ? QString() : QDir(project).filePath(kHistoryDirectory);
}

QString History::storedFile(const QString &hash) const { return QDir(directory()).filePath(kFilesDirectory + QLatin1Char('/') + hash); }

// ── Running ──

std::unique_ptr<History::Entry> History::capture(std::unique_ptr<Operation> operation) {
  if (!operation || !m_project->hasProject())
    return nullptr;
  auto entry = std::make_unique<Entry>();
  entry->sequence = m_nextSequence++;
  entry->time = QDateTime::currentDateTimeUtc();
  QString error;
  const QString snapshotDirectory = QDir(directory()).filePath(snapshotName(entry->sequence));
  QDir(snapshotDirectory).removeRecursively();
  if (!entry->snapshot.capture(snapshotDirectory, m_project->projectDirectory(), m_project->document(),
                               operation->documentPaths(*m_project), operation->copiedPaths(*m_project),
                               operation->movedPaths(*m_project), &error)) {
    emit errorOccurred(tr("%1 cannot be undone: %2").arg(operation->label(), error));
    return nullptr;
  }
  entry->operation = std::move(operation);
  return entry;
}

bool History::run(std::unique_ptr<Operation> operation, const std::function<bool()> &action) {
  std::unique_ptr<Entry> entry = capture(std::move(operation));
  if (!entry)
    return action();
  if (!action()) {
    rollBack(*entry);
    return false;
  }
  push(std::move(entry));
  return true;
}

Operation *History::begin(std::unique_ptr<Operation> operation) {
  // One that never ended, as its job could not start
  if (m_running)
    end(m_running->operation.get(), false, false);
  m_running = capture(std::move(operation));
  if (m_running)
    emit changed();
  return m_running ? m_running->operation.get() : nullptr;
}

void History::end(Operation *operation, bool succeeded, bool changed) {
  if (!operation || !m_running || m_running->operation.get() != operation)
    return;
  std::unique_ptr<Entry> entry = std::move(m_running);
  if (succeeded || changed) {
    entry->failed = !succeeded;
    push(std::move(entry));
  } else {
    rollBack(*entry);
    emit this->changed();
  }
}

// What it moved or copied goes back, as the operation did not happen, or stopped
// partway
void History::rollBack(Entry &entry) {
  QString error;
  if (!entry.snapshot.restoreFiles(m_project->projectDirectory(), &error))
    emit errorOccurred(error);
  entry.snapshot.discard();
}

void History::push(std::unique_ptr<Entry> entry) {
  m_entries.push_back(std::move(entry));
  prune();
  save();
  emit changed();
}

// Older snapshots go past the limit; operations neither undoable nor exported go,
// and then the recorded files nothing names
void History::prune() {
  int undoable = 0;
  for (auto it = m_entries.rbegin(); it != m_entries.rend(); ++it) {
    Entry &entry = **it;
    if (!entry.undoable)
      continue;
    if (++undoable > kLimit) {
      entry.snapshot.discard();
      entry.undoable = false;
    }
  }
  const std::vector<const Entry *> exported = ProjectExport::effectiveEntries(m_entries);
  const QSet<const Entry *> needed(exported.begin(), exported.end());
  m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(),
                                 [&](const std::unique_ptr<Entry> &entry) { return !entry->undoable && !needed.contains(entry.get()); }),
                  m_entries.end());

  QSet<QString> hashes;
  const auto collect = [&](const Entry &entry) {
    for (const RecordedCommand &command : entry.operation->commands) {
      for (const QString &hash : command.files)
        hashes.insert(hash);
    }
  };
  for (const auto &entry : m_entries)
    collect(*entry);
  if (m_running)
    collect(*m_running);
  QDir files(QDir(directory()).filePath(kFilesDirectory));
  for (const QString &name : files.entryList(QDir::Files)) {
    if (!hashes.contains(name))
      files.remove(name);
  }
}

void History::record(const QString &program, const QStringList &arguments, const QString &workingDirectory, int processors,
                     const QString &foamVersion) {
  if (!m_running)
    return;
  const QString caseDirectory = m_project->caseDirectory();
  RecordedCommand command;
  command.program = program;
  command.processors = processors;
  for (QString argument : arguments) {
    // The export's case is elsewhere
    if (!caseDirectory.isEmpty() && argument.startsWith(caseDirectory + QLatin1Char('/')))
      argument = argument.mid(caseDirectory.size() + 1);
    command.arguments.append(argument);
  }
  // The dictionaries as this command read them, by their contents
  const QDir caseDir(workingDirectory);
  const QDir files(QDir(directory()).filePath(kFilesDirectory));
  files.mkpath(QStringLiteral("."));
  QDirIterator it(caseDir.filePath(QStringLiteral("system")), QDir::Files, QDirIterator::Subdirectories);
  while (it.hasNext()) {
    const QString path = it.next();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
      continue;
    const QByteArray contents = file.readAll();
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(contents, QCryptographicHash::Sha256).toHex());
    if (!files.exists(hash)) {
      QSaveFile kept(files.filePath(hash));
      if (kept.open(QIODevice::WriteOnly)) {
        kept.write(contents);
        kept.commit();
      }
    }
    command.files.insert(caseDir.relativeFilePath(path), hash);
  }
  m_running->operation->commands.append(command);
  m_running->foamVersion = foamVersion;
}

void History::recordBuiltin(const QString &program, const QString &workingDirectory) {
  if (m_running)
    record(program, {}, workingDirectory, 1, m_running->foamVersion);
}

// ── Undoing ──

bool History::canUndo() const { return !m_entries.empty() && m_entries.back()->undoable && undoBlockedReason().isEmpty(); }

QString History::undoLabel() const {
  if (m_entries.empty() || !m_entries.back()->undoable)
    return {};
  const Entry &entry = *m_entries.back();
  return entry.failed ? tr("%1 (failed)").arg(entry.operation->label()) : entry.operation->label();
}

QString History::undoWarning() const {
  return m_entries.empty() || !m_entries.back()->undoable ? QString() : m_entries.back()->operation->undoWarning();
}

QString History::undoBlockedReason() const {
  if (m_running)
    return tr("Wait for %1 to finish.").arg(m_running->operation->label());
  if (m_runner && m_runner->isRunning())
    return tr("Wait for the OpenFOAM job to finish, or stop it.");
  return m_blocker ? m_blocker() : QString();
}

bool History::undo(bool confirmed) {
  if (m_entries.empty() || !m_entries.back()->undoable)
    return false;
  if (const QString reason = undoBlockedReason(); !reason.isEmpty()) {
    emit errorOccurred(reason);
    return false;
  }
  std::unique_ptr<Entry> entry = std::move(m_entries.back());
  if (!confirmed && !entry->operation->undoWarning().isEmpty()) {
    m_entries.back() = std::move(entry);
    return false;
  }
  m_entries.pop_back();
  const Operation &operation = *entry->operation;
  QString error;
  bool done = entry->snapshot.restoreFiles(m_project->projectDirectory(), &error) &&
              m_project->restoreDocument(entry->snapshot.documentPaths(), entry->snapshot.documentEntries());
  done = done && operation.afterRestore(*m_project, &error);
  entry->snapshot.discard();
  prune();
  save();
  if (!done)
    emit errorOccurred(tr("Undoing %1 did not finish: %2").arg(operation.label(), error));
  else
    Logger::info(tr("Undone: %1").arg(operation.label()));
  emit changed();
  emit undone({{QStringLiteral("kind"), operation.kind()},
               {QStringLiteral("label"), operation.label()},
               {QStringLiteral("tab"), operation.tab()},
               {QStringLiteral("tool"), operation.tool()},
               {QStringLiteral("params"), operation.params().toVariantMap()}});
  return done;
}

// ── On disk ──

void History::clear() {
  m_entries.clear();
  m_running.reset();
  m_nextSequence = 1;
}

void History::load() {
  if (m_loadedFrom == m_project->filePath())
    return;
  clear();
  m_loadedFrom = m_project->filePath();
  QFile file(QDir(directory()).filePath(kIndexFile));
  if (!m_loadedFrom.isEmpty() && file.open(QIODevice::ReadOnly)) {
    const QJsonObject index = QJsonDocument::fromJson(file.readAll()).object();
    for (const QJsonValue &value : index.value(QStringLiteral("operations")).toArray()) {
      const QJsonObject json = value.toObject();
      auto operation = Operation::create(json.value(QStringLiteral("kind")).toString(), json.value(QStringLiteral("params")).toObject());
      if (!operation)
        continue;
      for (const QJsonValue &command : json.value(QStringLiteral("commands")).toArray())
        operation->commands.append(RecordedCommand::fromJson(command.toObject()));
      auto entry = std::make_unique<Entry>();
      entry->operation = std::move(operation);
      entry->sequence = json.value(QStringLiteral("sequence")).toInt();
      entry->time = QDateTime::fromString(json.value(QStringLiteral("time")).toString(), Qt::ISODate);
      entry->undoable = json.value(QStringLiteral("undoable")).toBool();
      entry->failed = json.value(QStringLiteral("failed")).toBool();
      entry->foamVersion = json.value(QStringLiteral("foamVersion")).toString();
      const QString snapshotDirectory = QDir(directory()).filePath(snapshotName(entry->sequence));
      entry->snapshot = Snapshot::fromJson(snapshotDirectory, json.value(QStringLiteral("snapshot")).toObject());
      if (entry->undoable && !QDir(snapshotDirectory).exists())
        entry->undoable = false;
      m_nextSequence = qMax(m_nextSequence, entry->sequence + 1);
      m_entries.push_back(std::move(entry));
    }
  }
  emit changed();
}

void History::save() const {
  if (!m_project->hasProject())
    return;
  QJsonArray operations;
  for (const auto &entry : m_entries) {
    QJsonArray commands;
    for (const RecordedCommand &command : entry->operation->commands)
      commands.append(command.toJson());
    QJsonObject json{{QStringLiteral("kind"), entry->operation->kind()},
                     {QStringLiteral("label"), entry->operation->label()},
                     {QStringLiteral("params"), entry->operation->params()},
                     {QStringLiteral("sequence"), entry->sequence},
                     {QStringLiteral("time"), entry->time.toString(Qt::ISODate)},
                     {QStringLiteral("undoable"), entry->undoable},
                     {QStringLiteral("commands"), commands}};
    if (entry->failed)
      json.insert(QStringLiteral("failed"), true);
    if (!entry->foamVersion.isEmpty())
      json.insert(QStringLiteral("foamVersion"), entry->foamVersion);
    if (entry->undoable)
      json.insert(QStringLiteral("snapshot"), entry->snapshot.toJson());
    operations.append(json);
  }
  QDir().mkpath(directory());
  QSaveFile file(QDir(directory()).filePath(kIndexFile));
  if (!file.open(QIODevice::WriteOnly))
    return;
  file.write(QJsonDocument(QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("operations"), operations}}).toJson());
  file.commit();
}

// ── Export ──

QVariantMap History::exportSummary(bool includeMesh) const { return ProjectExport::summary(*this, *m_project, includeMesh); }

QString History::exportScript(bool includeMesh) const { return ProjectExport::script(*this, *m_project, includeMesh); }

bool History::exportProject(const QString &folder, bool includeMesh, bool zip) {
  QString error;
  QString written;
  const QString zipFile = QDir(folder).filePath(m_project->projectName() + QStringLiteral("-hpc.zip"));
  if (zip && QFileInfo::exists(zipFile)) {
    emit errorOccurred(tr("%1 already exists. Move it, or choose another folder.").arg(zipFile));
    return false;
  }
  // A zip is made from a folder written beside it for the while, so a <name>-hpc folder
  // already there does not stop it
  QTemporaryDir staging(QDir(folder).filePath(QStringLiteral(".ryujin-export-XXXXXX")));
  if (zip && !staging.isValid()) {
    emit errorOccurred(tr("Cannot write into %1: %2").arg(folder, staging.errorString()));
    return false;
  }
  if (!ProjectExport::write(*this, *m_project, zip ? staging.path() : folder, includeMesh, &written, &error)) {
    emit errorOccurred(error);
    return false;
  }
  if (zip) {
    if (!ZipArchive::writeFolder(written, zipFile, &error)) {
      emit errorOccurred(error);
      return false;
    }
    written = zipFile;
  }
  Logger::info(tr("Exported the project for running elsewhere: %1").arg(written));
  emit exported(written);
  return true;
}
