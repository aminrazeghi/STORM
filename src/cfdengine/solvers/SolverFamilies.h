#ifndef SOLVERFAMILIES_H
#define SOLVERFAMILIES_H

#include "SolverBase.h"

// The solver families: the only solver classes. Each overrides what its kind of solver
// does differently; individual solvers are entries of solvers.json.

/**
 * SegregatedSolver — pressure–velocity coupling: the SIMPLE, PISO, or PIMPLE block,
 * with residual control and relaxation when steady, and Courant-number time stepping
 * when transient. PISO is PIMPLE with one outer corrector.
 */
class SegregatedSolver : public SolverBase {
public:
  using SolverBase::SolverBase;

protected:
  QStringList familySections() const override;
  QList<Issue> generateAlgorithm(const CaseModel &model, const Region &region, DictBuilder &builder) const override;
};

/**
 * DensityBasedSolver — a central flux scheme (Kurganov or Tadmor) instead of a
 * pressure–velocity coupling block.
 */
class DensityBasedSolver : public SolverBase {
public:
  using SolverBase::SolverBase;

protected:
  QStringList familySections() const override { return {QStringLiteral("numerics.densityBased")}; }
  QList<Issue> generateAlgorithm(const CaseModel &model, const Region &region, DictBuilder &builder) const override;
};

/**
 * MultiRegionSolver — coupled fluid and solid regions: regionProperties, system/ and
 * constant/ per region, coupled interfaces, and splitMeshRegions before the solver.
 */
class MultiRegionSolver : public SolverBase {
public:
  using SolverBase::SolverBase;

  QStringList validBcTypes(const QString &field) const override;

protected:
  QStringList familySections() const override { return {QStringLiteral("regions"), QStringLiteral("numerics.pimple")}; }
  QList<Issue> validateFamily(const CaseModel &model) const override;
  QList<Issue> generateAlgorithm(const CaseModel &model, const Region &region, DictBuilder &builder) const override;
  QList<Command> meshSteps(const CaseModel &model) const override;
};

/**
 * SolidSolver — conduction only, in one solid region.
 */
class SolidSolver : public SolverBase {
public:
  using SolverBase::SolverBase;

protected:
  QStringList familySections() const override { return {QStringLiteral("numerics.conduction")}; }
  QList<Issue> validateFamily(const CaseModel &model) const override;
  QList<Issue> generateAlgorithm(const CaseModel &model, const Region &region, DictBuilder &builder) const override;
};

/**
 * InitSolver — a pre-step that initialises the flow, such as potentialFoam. It is
 * offered before a main solver rather than chosen as one.
 */
class InitSolver : public SolverBase {
public:
  using SolverBase::SolverBase;

protected:
  bool steady() const override { return true; }
  QList<Issue> generateAlgorithm(const CaseModel &model, const Region &region, DictBuilder &builder) const override;
};

#endif // !SOLVERFAMILIES_H
