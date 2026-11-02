#ifndef SOLVERBASE_H
#define SOLVERBASE_H

#include "ISolver.h"
#include "IPhysicsModule.h"
#include "SolverDefinition.h"

#include <QMap>

#include <memory>
#include <vector>

class IForkAdapter;

/**
 * SolverBase — what every family shares: the union of its modules' fields, boundary
 * conditions, sections, and checks; controlDict, decomposeParDict, and the skeleton of
 * fvSchemes and fvSolution; and the run pipeline: pre-steps, decomposePar, the solver,
 * reconstructPar. Families override only what differs.
 */
class SolverBase : public ISolver {
public:
  using Modules = std::vector<std::unique_ptr<IPhysicsModule>>;

  // regionModules is for multi-region families: the modules of each region type.
  // initDefinition, if any, is the flow-initialising pre-step, such as potentialFoam.
  SolverBase(SolverDefinition definition, Modules modules, std::map<QString, Modules> regionModules,
             const IForkAdapter &adapter, const SolverDefinition *initDefinition = nullptr);

  const SolverDefinition &definition() const override { return m_definition; }
  QVector<const IPhysicsModule *> modules() const override;
  QStringList requiredFields(const Region &region) const override;
  QStringList validBcTypes(const QString &field) const override;
  QStringList uiSections() const override;
  QList<Issue> validate(const CaseModel &model) const override;
  QList<Issue> generate(const CaseModel &model, DictBuilder &builder) const override;
  QList<Command> runSteps(const CaseModel &model) const override;
  QList<LogPattern> logPatterns() const override;

protected:
  // The modules of one region: those of its type for a multi-region family
  QVector<const IPhysicsModule *> modulesFor(const Region &region) const;
  // The family's own sections, such as its numerics
  virtual QStringList familySections() const { return {}; }
  virtual QList<Issue> validateFamily(const CaseModel &model) const;
  // controlDict, decomposeParDict, and the fvSchemes and fvSolution every case has
  virtual QList<Issue> generateCommon(const CaseModel &model, DictBuilder &builder) const;
  // After the modules: the algorithm's blocks, which need to know the fields
  virtual QList<Issue> generateAlgorithm(const CaseModel &, const Region &, DictBuilder &) const { return {}; }
  // What runs after the pre-steps and before the solver, such as splitMeshRegions
  virtual QList<Command> meshSteps(const CaseModel &) const { return {}; }
  // Whether time advances in this case: Euler, or steadyState
  virtual bool steady() const { return !m_definition.isTransient(); }

  static int processors(const CaseModel &model);
  const IForkAdapter &adapter() const { return m_adapter; }

private:
  SolverDefinition m_definition;
  Modules m_modules;
  std::map<QString, Modules> m_regionModules;
  const IForkAdapter &m_adapter;
  const SolverDefinition *m_initDefinition;
};

#endif // !SOLVERBASE_H
