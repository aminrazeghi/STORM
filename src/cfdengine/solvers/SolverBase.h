#ifndef SOLVERBASE_H
#define SOLVERBASE_H

#include "DictTemplate.h"
#include "ISolver.h"
#include "IPhysicsModule.h"
#include "SolverDefinition.h"

#include <map>
#include <memory>

class Catalog;
class ICaseLayout;
class IForkAdapter;

/**
 * SolverBase — what every family shares: interpreting the case through the blueprint;
 * controlDict, decomposeParDict, and the skeleton of fvSchemes and fvSolution; the
 * modules' entries, the addons', the 0/ files, and initialization; and the run
 * pipeline: init steps, decomposePar, the solver, reconstructPar. Families override
 * only what differs. Every path goes through the blueprint's layout.
 */
class SolverBase : public ISolver {
public:
  // One instance of each module the blueprint names, by id. initDefinition, if any, is
  // the flow-initialising step, such as potentialFoam. The adapter and catalog must
  // outlive the solver.
  SolverBase(SolverDefinition definition, std::map<QString, std::unique_ptr<IPhysicsModule>> modules,
             const IForkAdapter &adapter, const Catalog &catalog, const SolverDefinition *initDefinition = nullptr);

  const SolverDefinition &definition() const override { return m_definition; }
  EffectiveCase interpret(const CaseSetup &setup) const override;
  QList<Issue> validate(const EffectiveCase &effective) const override;
  QList<Issue> generate(const EffectiveCase &effective, DictBuilder &builder) const override;
  QList<Issue> preview(const EffectiveCase &effective, DictBuilder &builder) const override;
  StepPipeline pipeline(const EffectiveCase &effective, const QList<Command> &meshCommands = {}) const override;
  QList<LogPattern> logPatterns() const override;
  const SolverDefinition *initSolver() const override { return m_initDefinition; }
  // Whether the run initialises the flow with the init solver: case/run/initializeFlow
  bool initializesFlow(const EffectiveCase &effective) const;

protected:
  virtual QList<Issue> validateFamily(const EffectiveCase &) const { return {}; }
  // controlDict, decomposeParDict, and the fvSchemes and fvSolution every region has
  virtual QList<Issue> generateCommon(const EffectiveCase &effective, const ICaseLayout &layout, DictBuilder &builder) const;
  // After the modules, addons, and fields: the algorithm's blocks, which need to know
  // what the others wrote
  virtual QList<Issue> generateAlgorithm(const EffectiveCase &, const ModuleContext &) const { return {}; }
  // Whether time advances in this case: Euler, or steadyState
  virtual bool steady() const { return !m_definition.isTransient(); }

  // The type a patch of this role has in the mesh's boundary file; empty to leave it
  static QString meshPatchType(const QString &role);
  static int processors(const EffectiveCase &effective);
  const IForkAdapter &adapter() const { return m_adapter; }

private:
  // Whether a run rewrites the starting fields before the solver: an init step
  // (setFields with regions, potentialFoam, mapFields). Its fields are then written to
  // 0.orig, and the run copies them to 0 first, so it can run again, on another mesh too.
  bool restoresInitialFields(const EffectiveCase &effective) const;
  QList<Issue> write(const EffectiveCase &effective, DictBuilder &builder) const;
  QList<Issue> writeAddons(const EffectiveRegion &region, const ICaseLayout &layout, DictBuilder &builder) const;
  // ${item}, ${materialRho}, each parameter, a field's ${<key>Kind}, and a monitor's
  // ${<key>Results}
  DictTemplate::Vars addonVars(const EffectiveRegion &region, const EffectiveAddon &addon) const;

  SolverDefinition m_definition;
  std::map<QString, std::unique_ptr<IPhysicsModule>> m_modules;
  const IForkAdapter &m_adapter;
  const Catalog &m_catalog;
  const SolverDefinition *m_initDefinition;
};

#endif // !SOLVERBASE_H
