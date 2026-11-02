#include "SolverFamilies.h"

#include "ForkAdapter.h"
#include "modules/FieldFile.h"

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

QStringList SegregatedSolver::familySections() const {
  return {QStringLiteral("numerics.") + definition().algorithm};
}

QList<Issue> SegregatedSolver::generateAlgorithm(const CaseModel &model, const Region &region, DictBuilder &builder) const {
  const QString algorithm = definition().algorithm;
  DictNode &solution = builder.file(regionFile(model, region, QStringLiteral("system/fvSolution"))).root;
  DictNode &block = solution.sub(adapter().algorithmDict(algorithm));
  const QStringList fields = requiredFields(region);

  if (algorithm == QLatin1String("simple")) {
    block.set(QStringLiteral("nNonOrthogonalCorrectors"), 0).set(QStringLiteral("consistent"), QStringLiteral("yes"));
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
    // PISO is PIMPLE with one outer corrector
    block.set(QStringLiteral("nOuterCorrectors"), 1)
        .set(QStringLiteral("nCorrectors"), 2)
        .set(QStringLiteral("nNonOrthogonalCorrectors"), 0);
    // Every solver's last corrector solves to the tolerance
    DictNode &solvers = solution.sub(QStringLiteral("solvers"));
    for (const QString &key : solvers.keys()) {
      if (key.contains(QLatin1String("Final")) || !solvers.child(key))
        continue;
      DictNode &last = solvers.sub(finalKey(key));
      copyNode(*solvers.child(key), last);
      last.set(QStringLiteral("relTol"), 0);
    }
    solution.sub(QStringLiteral("relaxationFactors")).sub(QStringLiteral("equations")).set(QStringLiteral("\".*\""), 1);
    // Courant-number time stepping, as pimpleFoam/RAS/pitzDaily has it
    builder.file(QStringLiteral("system/controlDict"))
        .root.set(QStringLiteral("adjustTimeStep"), QStringLiteral("yes"))
        .set(QStringLiteral("maxCo"), model.runControls.value(QStringLiteral("maxCo"), 1).toDouble());
  }
  // Without a fixed pressure the level of p is set in one cell
  if (fields.contains(QStringLiteral("p")) && !hasFixedPressure(region))
    block.set(QStringLiteral("pRefCell"), 0).set(QStringLiteral("pRefValue"), 0);
  return {};
}

QList<Issue> DensityBasedSolver::generateAlgorithm(const CaseModel &model, const Region &region, DictBuilder &builder) const {
  // In fvSchemes in both forks (v2606 rhoCentralFoam/shockTube, 12 shockFluid/shockTube)
  builder.file(regionFile(model, region, QStringLiteral("system/fvSchemes")))
      .root.set(QStringLiteral("fluxScheme"), model.runControls.value(QStringLiteral("fluxScheme"), QStringLiteral("Kurganov")).toString());
  builder.file(QStringLiteral("system/controlDict"))
      .root.set(QStringLiteral("adjustTimeStep"), QStringLiteral("yes"))
      .set(QStringLiteral("maxCo"), model.runControls.value(QStringLiteral("maxCo"), 0.2).toDouble());
  return {};
}

QStringList MultiRegionSolver::validBcTypes(const QString &field) const {
  QStringList types = SolverBase::validBcTypes(field);
  // Between a fluid and a solid region
  if (field == QLatin1String("T"))
    types << QStringLiteral("compressible::turbulentTemperatureCoupledBaffleMixed")
          << QStringLiteral("compressible::turbulentTemperatureRadCoupledMixed");
  return types;
}

QList<Issue> MultiRegionSolver::validateFamily(const CaseModel &model) const {
  QList<Issue> issues;
  bool fluid = false;
  for (const Region &region : model.regions)
    fluid = fluid || region.type == QLatin1String("fluid");
  if (model.regions.size() < 2 || !fluid)
    issues << Issue::error(QStringLiteral("%1 needs a fluid region and at least one other.").arg(definition().id));
  return issues;
}

QList<Issue> MultiRegionSolver::generateAlgorithm(const CaseModel &, const Region &, DictBuilder &) const {
  return {Issue::notImplemented(QStringLiteral("multi-region cases (regionProperties and per-region numerics)"))};
}

QList<Command> MultiRegionSolver::meshSteps(const CaseModel &) const {
  // One mesh, split by cell zone into the regions
  return {{QStringLiteral("splitMeshRegions"), {QStringLiteral("-cellZones"), QStringLiteral("-overwrite")}, {}, false}};
}

QList<Issue> SolidSolver::validateFamily(const CaseModel &model) const {
  QList<Issue> issues = SolverBase::validateFamily(model);
  if (!model.regions.isEmpty() && model.regions.first().type != QLatin1String("solid"))
    issues << Issue::error(QStringLiteral("%1 solves a solid region.").arg(definition().id));
  return issues;
}

QList<Issue> SolidSolver::generateAlgorithm(const CaseModel &model, const Region &region, DictBuilder &builder) const {
  // As basic/laplacianFoam/flange has it
  builder.file(regionFile(model, region, QStringLiteral("system/fvSolution")))
      .root.sub(QStringLiteral("SIMPLE"))
      .set(QStringLiteral("nNonOrthogonalCorrectors"), 2);
  return {};
}

QList<Issue> InitSolver::generateAlgorithm(const CaseModel &model, const Region &region, DictBuilder &builder) const {
  // As basic/potentialFoam/cylinder has it
  builder.file(regionFile(model, region, QStringLiteral("system/fvSolution")))
      .root.sub(QStringLiteral("potentialFlow"))
      .set(QStringLiteral("nNonOrthogonalCorrectors"), 3);
  return {};
}
