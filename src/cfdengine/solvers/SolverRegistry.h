#ifndef SOLVERREGISTRY_H
#define SOLVERREGISTRY_H

#include "ISolver.h"
#include "SolverDefinition.h"

#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

#include <memory>

class Catalog;
class IForkAdapter;

/**
 * SolverRegistry — the solvers of solvers.json, with their blueprints, checked on load
 * against each other and the catalog, and the facet queries the Physics panel narrows
 * them with. Built-in solvers are data here; ISolverPlugin (README.md) is for adding
 * families or modules, not solvers.
 */
class SolverRegistry : public QObject {
  Q_OBJECT

public:
  // A facet of solvers.json, such as time with steady and transient
  struct Facet {
    QString id;
    QString label;
    bool multi = false;
    QStringList values;
    // Whether choosing a value narrows the solvers. Turbulence and rheology are
    // options checked against the solver instead.
    bool narrows = true;
  };

  // Loads the bundled :/ryujin/solvers/solvers.json, checked against its schema, with
  // the bundled catalog
  explicit SolverRegistry(QObject *parent = nullptr);
  // With another catalog, which must outlive the registry and its solvers; for tests
  explicit SolverRegistry(const Catalog &catalog, QObject *parent = nullptr);

  // Replaces what is loaded. False if anything is wrong; errors() lists all of it.
  bool load(const QByteArray &json);
  QStringList errors() const { return m_errors; }
  // Every "_todo" note of solvers.json, as "solvers.json: <where>: <note>"
  QStringList todos() const { return m_todos; }
  const Catalog &catalog() const { return m_catalog; }

  const QVector<Facet> &facets() const { return m_facets; }
  const QVector<SolverDefinition> &definitions() const { return m_definitions; }
  const SolverDefinition *definition(const QString &id) const;

  // ◐ tags count only where this adapter confirms them; none do without one
  void setForkAdapter(const IForkAdapter *adapter) { m_adapter = adapter; }

  // The solver of a definition, with its family's class and modules, for this fork.
  // Null for an unknown id. The adapter and the registry must outlive the solver.
  std::unique_ptr<ISolver> createSolver(const QString &id, const IForkAdapter &adapter) const;

  // selectedTags: facet id → a tag or a list of tags; every one must be supported
  QVector<const SolverDefinition *> matching(const QVariantMap &selectedTags, bool includeHidden = false,
                                             bool includeInit = false) const;

  // The ids of the solvers that support everything selected; hidden and init solvers
  // only if asked for
  Q_INVOKABLE QStringList matchingSolvers(const QVariantMap &selectedTags, bool includeHidden = false,
                                          bool includeInit = false) const;
  // The values of a facet that still leave at least one solver, given the other
  // selections
  Q_INVOKABLE QStringList availableTagValues(const QString &facet, const QVariantMap &selectedTags) const;
  // {"solver": id} when exactly one main solver matches, else {"candidates": [ids]}
  Q_INVOKABLE QVariantMap resolveSolver(const QVariantMap &selectedTags) const;

private:
  QStringList supportedTags(const SolverDefinition &definition, const QString &facet) const;
  void check(const QJsonObject &root);

  void checkBlueprint(SolverDefinition &definition, QStringList &problems) const;

  const Catalog &m_catalog;
  QVector<Facet> m_facets;
  QVector<SolverDefinition> m_definitions;
  QStringList m_errors;
  QStringList m_todos;
  const IForkAdapter *m_adapter = nullptr;
};

#endif // !SOLVERREGISTRY_H
