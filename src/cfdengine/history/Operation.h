#ifndef OPERATION_H
#define OPERATION_H

#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

class ProjectManager;

/** An OpenFOAM program an operation ran, as FoamJobRunner started it. */
struct RecordedCommand {
  QString program;
  QStringList arguments; // paths inside the case relative to it
  int processors = 1;
  // Each file of the case's system/ when it ran, by its path in the case, as the hash
  // its contents are kept under in the history
  QMap<QString, QString> files;

  QJsonObject toJson() const;
  static RecordedCommand fromJson(const QJsonObject &json);
};

/**
 * Operation — one thing done to a project that can be undone: importing an STL,
 * generating a mesh, extracting feature edges. History::run snapshots what it
 * declares before it runs, and undoing restores that snapshot, then applies the
 * operation's own rule (a mesh is removed rather than kept in every snapshot).
 *
 * An operation is its kind and parameters, so the history survives reopening the
 * project. Its commands are what Export for HPC writes into Allrun: only those of
 * operations with a chain (the mesh, the feature edges), and of each chain only
 * the operations since the last that started it over.
 */
class Operation {
public:
  explicit Operation(const QJsonObject &params = {}) : m_params(params) {}
  virtual ~Operation() = default;

  virtual QString kind() const = 0;
  // For "Undo <label>"
  virtual QString label() const = 0;
  // The tab and section that show it, to go back to after undoing it; an empty
  // section is the tab's last
  virtual QString tab() const = 0;
  virtual QString tool() const { return {}; }

  // What the snapshot keeps: paths in the project document, and files or directories
  // relative to the project directory, copied, or moved for those it deletes
  virtual QStringList documentPaths(const ProjectManager &project) const;
  virtual QStringList copiedPaths(const ProjectManager &project) const;
  virtual QStringList movedPaths(const ProjectManager &project) const;
  // What undoing does once the snapshot is back
  virtual bool afterRestore(ProjectManager &project, QString *error) const;
  // Asked before undoing; empty to undo without asking
  virtual QString undoWarning() const { return {}; }

  // Export: the chain its commands belong to, empty for none (the Geometry tab's,
  // whose result is exported as the final STL); whether it starts that chain over;
  // whether it makes an earlier operation of the chain, and what followed it, moot
  virtual QString chain() const { return {}; }
  virtual bool resetsChain() const { return false; }
  virtual bool supersedes(const Operation &earlier) const;
  // Whether its commands alone remake what it did; false for one done in STORM
  // itself, or from a file outside the project
  virtual bool reproducible() const { return true; }

  QJsonObject params() const { return m_params; }
  QString param(const QString &key) const { return m_params.value(key).toString(); }

  QVector<RecordedCommand> commands;

  // The operation of a kind, or nullptr for an unknown one
  static std::unique_ptr<Operation> create(const QString &kind, const QJsonObject &params);

protected:
  QJsonObject m_params;
};

namespace CasePaths {
// Relative to the project directory: the case, and a path inside it
QString caseRelative(const ProjectManager &project, const QString &path = {});
// The geometry/ entry of an STL, relative to the project directory; empty if none
QString geometryFile(const ProjectManager &project, const QString &id);
// processor* of the case, relative to the project directory
QStringList processorDirectories(const ProjectManager &project);
extern const QString polyMesh;
extern const QString meshSteps;
extern const QStringList stepNames; // block, castellated, snapped, layers
} // namespace CasePaths

#endif // !OPERATION_H
