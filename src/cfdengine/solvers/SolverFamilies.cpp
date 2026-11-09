#include "SolverFamilies.h"

#include "ForkAdapter.h"
#include "ICaseLayout.h"

namespace {

// A copy of a solver entry, for its Final variant
void copyNode(const DictNode &from, DictNode &to) {
  for (const DictNode::Entry &entry : from.entries()) {
    if (entry.dict)
      copyNode(*entry.dict, to.sub(entry.key));
    else
      to.set(entry.key, entry.value);
  }
}

// "p" → "pFinal"; "\"(k|epsilon)\"" → "\"(k|epsilon)Final\""
QString finalKey(const QString &key) {
  if (key.endsWith(QLatin1Char('"')))
    return key.chopped(1) + QStringLiteral("Final\"");
  return key + QStringLiteral("Final");
}

} // namespace

QList<Issue> SegregatedSolver::generateAlgorithm(const EffectiveCase &effective, const ModuleContext &context) const {
  const QString algorithm = definition().algorithm;
  const EffectiveRegion &region = context.region;
  DictNode &solution = context.solution();
  DictNode &block = solution.sub(adapter().algorithmDict(algorithm));
  const QStringList fields = region.fieldNames();

  if (algorithm == QLatin1String("simple")) {
    block.setDefault(QStringLiteral("nNonOrthogonalCorrectors"), 0).setDefault(QStringLiteral("consistent"), QStringLiteral("yes"));
    DictNode &residuals = block.sub(QStringLiteral("residualControl"));
    QStringList others;
    for (const QString &field : fields) {
      if (field == QLatin1String("p") || field == QLatin1String("p_rgh"))
        residuals.set(field, 1e-2);
      else if (field == QLatin1String("U"))
        residuals.set(field, 1e-3);
      else if (field != QLatin1String("nut") && field != QLatin1String("alphat"))
        others << field;
    }
    if (!others.isEmpty())
      residuals.set(QStringLiteral("\"(%1)\"").arg(others.join(QLatin1Char('|'))), 1e-3);
    // SIMPLEC (consistent) takes high relaxation
    DictNode &equations = solution.sub(QStringLiteral("relaxationFactors")).sub(QStringLiteral("equations"));
    equations.set(QStringLiteral("U"), 0.9).set(QStringLiteral("\".*\""), 0.9);
  } else {
    // PISO is PIMPLE with one outer corrector; a module's own choices stay
    block.setDefault(QStringLiteral("nOuterCorrectors"), 1)
        .setDefault(QStringLiteral("nCorrectors"), 2)
        .setDefault(QStringLiteral("nNonOrthogonalCorrectors"), 0);
    // Every solver's last corrector solves to the tolerance; a pattern such as
    // "alpha.water.*" already covers its Final
    DictNode &solvers = solution.sub(QStringLiteral("solvers"));
    for (const QString &key : solvers.keys()) {
      if (key.contains(QLatin1String("Final")) || key.endsWith(QLatin1String(".*\"")) || !solvers.child(key))
        continue;
      DictNode &last = solvers.sub(finalKey(key));
      copyNode(*solvers.child(key), last);
      last.set(QStringLiteral("relTol"), 0);
    }
    solution.sub(QStringLiteral("relaxationFactors")).sub(QStringLiteral("equations")).set(QStringLiteral("\".*\""), 1);
    // Courant-number time stepping, as pimpleFoam/RAS/pitzDaily has it
    context.caseFile(CaseFile::controlDict())
        .root.set(QStringLiteral("adjustTimeStep"), QStringLiteral("yes"))
        .set(QStringLiteral("maxCo"), effective.caseValue(QStringLiteral("time/maxCo"), 1).toDouble());
  }
  // Without a fixed pressure the level of p is set in one cell
  if (fields.contains(QStringLiteral("p")) && !region.fixesPressure())
    block.set(QStringLiteral("pRefCell"), 0).set(QStringLiteral("pRefValue"), 0);
  return {};
}

QList<Issue> DensityBasedSolver::generateAlgorithm(const EffectiveCase &effective, const ModuleContext &context) const {
  // In fvSchemes in both forks (v2606 rhoCentralFoam/shockTube, 12 shockFluid/shockTube)
  context.schemes().set(QStringLiteral("fluxScheme"),
                        effective.caseValue(QStringLiteral("run/fluxScheme"), QStringLiteral("Kurganov")).toString());
  context.caseFile(CaseFile::controlDict())
      .root.set(QStringLiteral("adjustTimeStep"), QStringLiteral("yes"))
      .set(QStringLiteral("maxCo"), effective.caseValue(QStringLiteral("time/maxCo"), 0.2).toDouble());
  return {};
}

QList<Issue> MultiRegionSolver::validateFamily(const EffectiveCase &effective) const {
  bool fluid = false;
  for (const EffectiveRegion &region : effective.regions)
    fluid = fluid || region.type == QLatin1String("fluid");
  if (effective.regions.size() < 2 || !fluid)
    return {Issue::error(QStringLiteral("%1 needs a fluid region and at least one other.").arg(definition().id))};
  return {};
}

QList<Issue> MultiRegionSolver::generateAlgorithm(const EffectiveCase &, const ModuleContext &) const {
  return {Issue::notImplemented(QStringLiteral("multi-region numerics (each region's PIMPLE and solvers)"))};
}

QList<Issue> SolidSolver::generateAlgorithm(const EffectiveCase &, const ModuleContext &context) const {
  // As basic/laplacianFoam/flange has it
  context.solution().sub(QStringLiteral("SIMPLE")).set(QStringLiteral("nNonOrthogonalCorrectors"), 2);
  return {};
}

QList<Issue> InitSolver::generateAlgorithm(const EffectiveCase &, const ModuleContext &context) const {
  // As basic/potentialFoam/cylinder has it
  context.solution().sub(QStringLiteral("potentialFlow")).set(QStringLiteral("nNonOrthogonalCorrectors"), 3);
  return {};
}
