#ifndef ISOLVER_H
#define ISOLVER_H

#include "Command.h"
#include "DictBuilder.h"
#include "EffectiveCase.h"
#include "Issue.h"
#include "StepPipeline.h"
#include "scope/CaseSetup.h"

#include <QList>
#include <QString>

struct SolverDefinition;

// A line of the solver's output worth following, for the convergence monitor
struct LogPattern {
  // "time", "residual", "continuity", or "courant"
  QString name;
  QString pattern;
};

/**
 * ISolver — what the rest of STORM uses of a solver. A solver is its definition from
 * solvers.json (with its blueprint), a family class, and the physics modules it
 * composes. It holds no case state, so one instance serves any number of cases: each
 * call is given the case, as a CaseSetup or the EffectiveCase interpret() makes of it.
 */
class ISolver {
public:
  virtual ~ISolver() = default;

  virtual const SolverDefinition &definition() const = 0;

  // The case as this solver sees it: its regions, fields, conditions, and issues
  virtual EffectiveCase interpret(const CaseSetup &setup) const = 0;
  virtual QList<Issue> validate(const EffectiveCase &effective) const = 0;
  // Fills builder with every file of the case. With an error among the issues the
  // builder is left empty, so nothing partial or wrong is written.
  virtual QList<Issue> generate(const EffectiveCase &effective, DictBuilder &builder) const = 0;
  // As generate, but leaves what could be written in builder even with errors, for
  // looking at what a solver writes so far. Never write it into a case.
  virtual QList<Issue> preview(const EffectiveCase &effective, DictBuilder &builder) const = 0;
  // The steps that run the case, after meshCommands (the mesh stage, listed for its
  // state only), hashed from the files the case would have
  virtual StepPipeline pipeline(const EffectiveCase &effective, const QList<Command> &meshCommands = {}) const = 0;
  // The commands to run after the mesh, in order
  QList<Command> runSteps(const EffectiveCase &effective) const { return pipeline(effective).commands(); }

  virtual QList<LogPattern> logPatterns() const = 0;
  // The solver that can initialise this one's flow before it runs (potentialFoam), or none
  virtual const SolverDefinition *initSolver() const { return nullptr; }
};

#endif // !ISOLVER_H
