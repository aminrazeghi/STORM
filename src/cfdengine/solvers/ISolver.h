#ifndef ISOLVER_H
#define ISOLVER_H

#include "../CaseModel.h"
#include "Command.h"
#include "DictBuilder.h"
#include "Issue.h"
#include "Region.h"

#include <QList>
#include <QStringList>
#include <QVector>

class IPhysicsModule;
struct SolverDefinition;

// A line of the solver's output worth following, for the convergence monitor
struct LogPattern {
  // "time", "residual", "continuity", or "courant"
  QString name;
  QString pattern;
};

/**
 * ISolver — what the rest of Ryujin uses of a solver. A solver is its definition from
 * solvers.json, a family class, and the physics modules it composes. It holds no case
 * state, so one instance serves any number of cases.
 */
class ISolver {
public:
  virtual ~ISolver() = default;

  virtual const SolverDefinition &definition() const = 0;
  virtual QVector<const IPhysicsModule *> modules() const = 0;

  virtual QStringList requiredFields(const Region &region) const = 0;
  virtual QStringList validBcTypes(const QString &field) const = 0;

  virtual QStringList uiSections() const = 0;

  virtual QList<Issue> validate(const CaseModel &model) const = 0;
  // Fills builder with every file of the case. With an error among the issues the
  // builder is left empty, so nothing partial or wrong is written.
  virtual QList<Issue> generate(const CaseModel &model, DictBuilder &builder) const = 0;
  virtual QList<Command> runSteps(const CaseModel &model) const = 0;

  virtual QList<LogPattern> logPatterns() const = 0;
};

#endif // !ISOLVER_H
