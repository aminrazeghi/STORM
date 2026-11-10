#include "SolverFamilies.h"

#include "DictTemplate.h"
#include "ForkAdapter.h"
#include "ICaseLayout.h"

#include <QJsonArray>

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

  // The equations solved for, besides the pressure, one entry each, so each has its own
  // residual and relaxation factor: k and epsilon apart, not "(k|epsilon)" or ".*"
  QStringList equations;
  for (const QString &field : fields) {
    const bool pressure = field == QLatin1String("p") || field == QLatin1String("p_rgh");
    const bool computed = field == QLatin1String("nut") || field == QLatin1String("alphat") || field.startsWith(QLatin1String("alpha."));
    if (!pressure && !computed)
      equations << field;
  }
  DictNode &relaxation = solution.sub(QStringLiteral("relaxationFactors")).sub(QStringLiteral("equations"));

  if (algorithm == QLatin1String("simple")) {
    block.setDefault(QStringLiteral("consistent"), QStringLiteral("yes")).setDefault(QStringLiteral("nNonOrthogonalCorrectors"), 1);
    DictNode &residuals = block.sub(QStringLiteral("residualControl"));
    DictNode &fieldRelaxation = solution.sub(QStringLiteral("relaxationFactors")).sub(QStringLiteral("fields"));
    for (const QString &field : fields) {
      if (field == QLatin1String("p") || field == QLatin1String("p_rgh")) {
        residuals.set(field, 1e-4);
        fieldRelaxation.set(field, 0.75);
      }
    }
    // The momentum and other equations at 0.75, the turbulence fields at 0.5
    for (const QString &field : std::as_const(equations)) {
      residuals.set(field, 1e-4);
      const bool turbulence = field == QLatin1String("k") || field == QLatin1String("epsilon") ||
                              field == QLatin1String("omega") || field == QLatin1String("nuTilda");
      relaxation.set(field, turbulence ? 0.5 : 0.75);
    }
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
    for (const QString &field : std::as_const(equations))
      relaxation.set(field, 1);
    // Courant-number time stepping, as pimpleFoam/RAS/pitzDaily has it
    context.caseFile(CaseFile::controlDict())
        .root.set(QStringLiteral("adjustTimeStep"), QStringLiteral("yes"))
        .set(QStringLiteral("maxCo"), effective.caseValue(QStringLiteral("time/maxCo"), 1).toDouble());
  }
  // Without a fixed pressure the level of p is set at one place: a cell, or the cell
  // holding a point (the operating conditions)
  if ((fields.contains(QStringLiteral("p")) || fields.contains(QStringLiteral("p_rgh"))) && !region.fixesPressure()) {
    const QJsonValue point = region.operating.value(QStringLiteral("pRefPoint"));
    if (point.isArray() && point.toArray().size() == 3)
      block.set(QStringLiteral("pRefPoint"), DictTemplate::foamValue(point));
    else
      block.set(QStringLiteral("pRefCell"), region.operating.value(QStringLiteral("pRefCell")).toInt(0));
    block.set(QStringLiteral("pRefValue"), region.operating.value(QStringLiteral("pRefValue")).toDouble(0));
  }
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
