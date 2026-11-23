#ifndef SOLVERFAMILIES_H
#define SOLVERFAMILIES_H

#include "SolverBase.h"

// The solver families: the only solver classes. Each overrides what its kind of solver
// does differently; individual solvers are entries of solvers.json.

/**
 * SegregatedSolver — pressure–velocity coupling: the SIMPLE, PISO, or PIMPLE block,
 * with residual control and relaxation when steady, and Courant-number time stepping
 * when transient and the solver adjusts its step (SolverDefinition::adjustableTimeStep).
 * PISO is PIMPLE with one outer corrector.
 */
class SegregatedSolver : public SolverBase {
public:
  using SolverBase::SolverBase;

protected:
  QList<Issue> generateAlgorithm(const EffectiveCase &effective, const ModuleContext &context) const override;
};

/**
 * DensityBasedSolver — a central flux scheme (Kurganov or Tadmor) instead of a
 * pressure–velocity coupling block.
 */
class DensityBasedSolver : public SolverBase {
public:
  using SolverBase::SolverBase;

protected:
  QList<Issue> generateAlgorithm(const EffectiveCase &effective, const ModuleContext &context) const override;
};

/**
 * MultiRegionSolver — coupled fluid and solid regions, each with its own files (the
 * blueprint's multiRegion layout), regionProperties or controlDict's regionSolvers,
 * coupled interfaces, and splitMeshRegions before the solver.
 */
class MultiRegionSolver : public SolverBase {
public:
  using SolverBase::SolverBase;

protected:
  QList<Issue> validateFamily(const EffectiveCase &effective) const override;
  QList<Issue> generateAlgorithm(const EffectiveCase &effective, const ModuleContext &context) const override;
};

/**
 * SolidSolver — conduction only, in one solid region.
 */
class SolidSolver : public SolverBase {
public:
  using SolverBase::SolverBase;

protected:
  QList<Issue> generateAlgorithm(const EffectiveCase &effective, const ModuleContext &context) const override;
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
  QList<Issue> generateAlgorithm(const EffectiveCase &effective, const ModuleContext &context) const override;
};

#endif // !SOLVERFAMILIES_H
