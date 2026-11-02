#ifndef PHYSICSSETUP_H
#define PHYSICSSETUP_H

#include "solvers/ForkAdapter.h"
#include "solvers/SolverRegistry.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

class ProjectManager;

/**
 * PhysicsSetup — the Physics tab's view of the solver registry and the project's
 * physics: the facets to choose from, the solvers they leave, the chosen solver and
 * what it needs, and the settings of the case's region. Edits apply to the project at
 * once and save it.
 */
class PhysicsSetup : public QObject {
  Q_OBJECT
  // The facets that narrow the solvers, in order: {id, label, multi, values}
  Q_PROPERTY(QVariantList facets READ facets CONSTANT)
  // Every solver of solvers.json: {id, displayName, family, algorithm, tags, hidden, role, tier}
  Q_PROPERTY(QVariantList solvers READ solvers CONSTANT)
  Q_PROPERTY(QStringList registryErrors READ registryErrors CONSTANT)
  Q_PROPERTY(QString solver READ solver NOTIFY solverChanged)
  Q_PROPERTY(bool hasSolver READ hasSolver NOTIFY solverChanged)
  // The chosen solver: its definition, modules, fields, run steps, the models it allows,
  // and "unfinished": what of its case Ryujin cannot generate yet. Empty with none.
  Q_PROPERTY(QVariantMap solverInfo READ solverInfo NOTIFY solverChanged)
  // The first region's settings, "<module>.<setting>"
  Q_PROPERTY(QVariantMap regionValues READ regionValues NOTIFY regionChanged)

public:
  explicit PhysicsSetup(ProjectManager *project, QObject *parent = nullptr);

  QVariantList facets() const;
  QVariantList solvers() const;
  QStringList registryErrors() const { return m_registry.errors(); }
  QString solver() const;
  bool hasSolver() const;
  QVariantMap solverInfo() const;
  QVariantMap regionValues() const;

  Q_INVOKABLE QStringList availableTagValues(const QString &facet, const QVariantMap &selectedTags) const;
  Q_INVOKABLE QVariantMap resolveSolver(const QVariantMap &selectedTags) const;
  Q_INVOKABLE QStringList matchingSolvers(const QVariantMap &selectedTags) const;
  // A main solver of the registry, or "" for none. Settings the solver cannot take,
  // such as a turbulence model it lacks, change to ones it can.
  Q_INVOKABLE bool setSolver(const QString &id);
  Q_INVOKABLE void setRegionValue(const QString &key, const QVariant &value);
  Q_INVOKABLE QStringList bcTypes(const QString &field) const;

signals:
  void solverChanged();
  void regionChanged();

private:
  std::unique_ptr<ISolver> createSolver() const;
  QStringList allowedTurbulenceModels(const SolverDefinition &definition) const;
  QStringList allowedRheologyModels(const SolverDefinition &definition) const;

  ProjectManager *m_project;
  SolverRegistry m_registry;
  // Ryujin runs ESI releases; the newest's names and features
  std::unique_ptr<IForkAdapter> m_adapter;
};

#endif // !PHYSICSSETUP_H
