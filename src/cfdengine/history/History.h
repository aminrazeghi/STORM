#ifndef HISTORY_H
#define HISTORY_H

#include "Operation.h"
#include "Snapshot.h"

#include <QDateTime>
#include <QObject>
#include <QVariantMap>

#include <functional>
#include <memory>
#include <vector>

class FoamJobRunner;
class ProjectManager;

/**
 * History — the project's operations, newest last, each with the snapshot taken
 * before it ran and the OpenFOAM commands it ran. Undo is linear: only the newest
 * can be undone, so nothing is left made from what was undone.
 *
 * It lives in <project>/.ryujin/history: history.json, a directory per snapshot, and
 * files/, the contents of the case's system/ when each command ran, by hash. The
 * newest kLimit operations keep their snapshots; older ones keep only their commands,
 * while Export for HPC still needs them.
 */
class History : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
  Q_PROPERTY(QString undoLabel READ undoLabel NOTIFY changed)
  // Asked before undoing the newest operation; empty for none
  Q_PROPERTY(QString undoWarning READ undoWarning NOTIFY changed)
  // Why nothing can be undone now (a job running); empty if it can
  Q_PROPERTY(QString undoBlockedReason READ undoBlockedReason NOTIFY changed)

public:
  static constexpr int kLimit = 30;

  struct Entry {
    std::unique_ptr<Operation> operation;
    Snapshot snapshot;
    int sequence = 0;
    QDateTime time;
    bool undoable = true;
    bool failed = false;
    QString foamVersion;
  };

  History(ProjectManager *project, FoamJobRunner *runner, QObject *parent = nullptr);
  ~History() override;

  // What else keeps undo from running now, such as MeshWorkflow being busy
  void setBlocker(std::function<QString()> blocker) { m_blocker = std::move(blocker); }

  // A synchronous operation: snapshot, then the action. One that fails changed
  // nothing it reports, and its snapshot is put back and dropped. Without a project
  // the action alone runs.
  bool run(std::unique_ptr<Operation> operation, const std::function<bool()> &action);
  // An operation that ends later, such as a job: snapshot now, and the commands
  // FoamJobRunner starts until end() belong to it. nullptr without a project, or
  // if the snapshot could not be taken (reported).
  Operation *begin(std::unique_ptr<Operation> operation);
  // succeeded false: changed says whether it left something to undo (a failed
  // snappyHexMesh leaves a block mesh); if not, its snapshot is put back and dropped
  void end(Operation *operation, bool succeeded, bool changed = true);
  Operation *running() const { return m_running ? m_running->operation.get() : nullptr; }
  // A step of the running operation that Ryujin does itself rather than through an
  // OpenFOAM program, such as copying 0.orig to 0 (Command::restoreInitialFields), so
  // Allrun repeats it in its place among the commands
  void recordBuiltin(const QString &program, const QString &workingDirectory);

  bool canUndo() const;
  QString undoLabel() const;
  QString undoWarning() const;
  QString undoBlockedReason() const;
  // Undoes the newest operation; one with an undoWarning needs confirmed
  Q_INVOKABLE bool undo(bool confirmed = false);

  const std::vector<std::unique_ptr<Entry>> &entries() const { return m_entries; }
  // Where a recorded file's contents are kept, by its hash
  QString storedFile(const QString &hash) const;
  QString directory() const;

  // Export for HPC (ProjectExport)
  Q_INVOKABLE QVariantMap exportSummary(bool includeMesh) const;
  Q_INVOKABLE QString exportScript(bool includeMesh) const;
  // With zip, <folder>/<name>-hpc.zip holds the export, and the folder is not kept
  Q_INVOKABLE bool exportProject(const QString &folder, bool includeMesh, bool zip = false);

signals:
  void changed();
  // {kind, label, tab, tool, params}: the project's files and document are back as
  // they were before it
  void undone(const QVariantMap &operation);
  void errorOccurred(const QString &message);
  void exported(const QString &directory);

private:
  void load();
  void save() const;
  void clear();
  std::unique_ptr<Entry> capture(std::unique_ptr<Operation> operation);
  void push(std::unique_ptr<Entry> entry);
  void rollBack(Entry &entry);
  void prune();
  void record(const QString &program, const QStringList &arguments, const QString &workingDirectory, int processors,
              const QString &foamVersion);

  ProjectManager *m_project;
  FoamJobRunner *m_runner;
  std::function<QString()> m_blocker;
  std::vector<std::unique_ptr<Entry>> m_entries;
  std::unique_ptr<Entry> m_running;
  int m_nextSequence = 1;
  QString m_loadedFrom;
};

#endif // !HISTORY_H
