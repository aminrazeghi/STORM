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

namespace {

// A segregated algorithm in one region's fvSolution: SIMPLE or PISO/PIMPLE, each equation's
// residual and relaxation factor, Final solvers, and the reference pressure where nothing
// fixes it. A single-region solver's, and each fluid region's of a conjugate heat transfer case
void segregatedAlgorithm(const SolverDefinition &definitionOf, const IForkAdapter &adapterOf, const EffectiveCase &effective,
                         const ModuleContext &context) {
  const auto definition = [&definitionOf]() -> const SolverDefinition & { return definitionOf; };
  const auto adapter = [&adapterOf]() -> const IForkAdapter & { return adapterOf; };
  const QString algorithm = definition().algorithm;
  const EffectiveRegion &region = context.region;
  DictNode &solution = context.solution();
  DictNode &block = solution.sub(adapter().algorithmDict(algorithm));
  const QStringList fields = region.fieldNames();

  // The equations solved for, besides the pressure, one entry each, so each has its own
  // residual and relaxation factor: k and epsilon apart, not "(k|epsilon)" or ".*". T is
  // solved as h where the energy module solves it
  QStringList equations;
  QStringList pressures;
  for (const QString &field : fields) {
    const QString equation = region.equationOf(field);
    const bool pressure = equation == QLatin1String("p") || equation == QLatin1String("p_rgh");
    const bool computed = equation.isEmpty() || field == QLatin1String("nut") || field == QLatin1String("alphat") ||
                          field.startsWith(QLatin1String("alpha."));
    if (pressure)
      pressures << equation;
    else if (!computed)
      equations << equation;
  }
  DictNode &relaxation = solution.sub(QStringLiteral("relaxationFactors")).sub(QStringLiteral("equations"));

  if (algorithm == QLatin1String("simple")) {
    // SIMPLEC where the solver has it: buoyantSimpleFoam's pressure equation has none
    // (v2606 pEqn.H reads no consistent), so its p_rgh is relaxed as plain SIMPLE
    if (!pressures.contains(QStringLiteral("p_rgh")))
      block.setDefault(QStringLiteral("consistent"), QStringLiteral("yes"));
    block.setDefault(QStringLiteral("nNonOrthogonalCorrectors"), 1);
    // A module's own factors stay (a buoyant flow's are lower, as its tutorials have them)
    DictNode &residuals = block.sub(QStringLiteral("residualControl"));
    DictNode &fieldRelaxation = solution.sub(QStringLiteral("relaxationFactors")).sub(QStringLiteral("fields"));
    for (const QString &pressure : std::as_const(pressures)) {
      residuals.setDefault(pressure, 1e-4);
      fieldRelaxation.setDefault(pressure, 0.75);
    }
    // The momentum and other equations at 0.75, the turbulence fields at 0.5
    for (const QString &field : std::as_const(equations)) {
      residuals.setDefault(field, 1e-4);
      const bool turbulence = field == QLatin1String("k") || field == QLatin1String("epsilon") ||
                              field == QLatin1String("omega") || field == QLatin1String("nuTilda");
      relaxation.setDefault(field, turbulence ? 0.5 : 0.75);
    }
  } else {
    // A module's own choices stay. ESI's PISO block (icoFoam/cavity, pisoFoam/RAS/cavity)
    // has the pressure correctors only: pisoControl reads it as PIMPLE with one outer
    // corrector, its default. Foundation runs PISO as a PIMPLE block of the same
    // entries (12: incompressibleFluid/cavity), and pimpleFoam names its one outer
    // corrector (v2606 pimpleFoam/RAS/pitzDaily has nOuterCorrectors 1 by default)
    if (definition().algorithm == QLatin1String("pimple"))
      block.setDefault(QStringLiteral("nOuterCorrectors"), 1);
    block.setDefault(QStringLiteral("nCorrectors"), 2).setDefault(QStringLiteral("nNonOrthogonalCorrectors"), 0);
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
      relaxation.setDefault(field, 1);
    // Courant-number time stepping, as pimpleFoam/RAS/pitzDaily has it in both forks;
    // a solver that keeps deltaT (icoFoam, pisoFoam: no setDeltaT in v2606's sources)
    // gets neither entry, as icoFoam/cavity and 12's incompressibleFluid/cavity have none
    if (definition().adjustableTimeStep())
      context.caseFile(CaseFile::controlDict())
          .root.set(QStringLiteral("adjustTimeStep"), QStringLiteral("yes"))
          .set(QStringLiteral("maxCo"), effective.caseValue(QStringLiteral("time/maxCo"), 1).toDouble());
  }
  // Without a fixed pressure the level of p is set at one place: a cell, or the cell
  // holding a point (the operating conditions)
  if (!pressures.isEmpty() && !region.fixesPressure()) {
    const QJsonValue point = region.operating.value(QStringLiteral("pRefPoint"));
    if (point.isArray() && point.toArray().size() == 3)
      block.set(QStringLiteral("pRefPoint"), DictTemplate::foamValue(point));
    else
      block.set(QStringLiteral("pRefCell"), region.operating.value(QStringLiteral("pRefCell")).toInt(0));
    block.set(QStringLiteral("pRefValue"), region.operating.value(QStringLiteral("pRefValue")).toDouble(region.defaultPRefValue()));
  }
}

} // namespace

QList<Issue> SegregatedSolver::generateAlgorithm(const EffectiveCase &effective, const ModuleContext &context) const {
  segregatedAlgorithm(definition(), adapter(), effective, context);
  return {};
}

QList<Issue> DensityBasedSolver::generateAlgorithm(const EffectiveCase &effective, const ModuleContext &context) const {
  // In fvSchemes in both forks (v2606 rhoCentralFoam/shockTube, 12 shockFluid/shockTube)
  context.schemes().set(QStringLiteral("fluxScheme"),
                        effective.caseValue(QStringLiteral("run/fluxScheme"), QStringLiteral("Kurganov")).toString());
  if (definition().adjustableTimeStep())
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

QList<Issue> MultiRegionSolver::generateAlgorithm(const EffectiveCase &effective, const ModuleContext &context) const {
  const EffectiveRegion &region = context.region;
  const QString algorithm = definition().algorithm;
  // Regions meshed together by snappyHexMesh have skewed cells at their interfaces: full
  // non-orthogonal correction overshot there and a heat exchanger's bundle ran away (424 K,
  // then below 0 K, in 14 iterations), so limited, as v2606's snapped CHT tutorials
  // (cpuCabinet, heatExchanger) and hx_case have it. A Numerics override wins.
  context.schemes().sub(QStringLiteral("laplacianSchemes")).set(QStringLiteral("default"), QStringLiteral("Gauss linear limited corrected 0.33"));
  context.schemes().sub(QStringLiteral("snGradSchemes")).set(QStringLiteral("default"), QStringLiteral("limited corrected 0.33"));
  if (region.type == QLatin1String("fluid")) {
    segregatedAlgorithm(definition(), adapter(), effective, context);
  } else {
    // A solid: its energy alone (snappyMultiRegionHeater's solids)
    DictNode &solution = context.solution();
    solution.sub(adapter().algorithmDict(algorithm)).setDefault(QStringLiteral("nNonOrthogonalCorrectors"), context.steady ? 1 : 0);
    const QString h = region.equationOf(QStringLiteral("T"));
    if (context.steady) {
      solution.sub(QStringLiteral("relaxationFactors")).sub(QStringLiteral("equations")).setDefault(h, 1);
    } else {
      DictNode &solvers = solution.sub(QStringLiteral("solvers"));
      if (const DictNode *each = solvers.child(h)) {
        DictNode &last = solvers.sub(finalKey(h));
        copyNode(*each, last);
        last.set(QStringLiteral("relTol"), 0);
      }
    }
  }
  // The case's own fvSchemes and fvSolution, which the solver reads besides each region's:
  // the outer correctors that couple the regions (snappyMultiRegionHeater's, v2606)
  DictNode &caseSolution = context.caseFile(CaseFile::fvSolution()).root;
  caseSolution.sub(QStringLiteral("PIMPLE")).setDefault(QStringLiteral("nOuterCorrectors"), 1);
  DictNode &caseSchemes = context.caseFile(CaseFile::fvSchemes()).root;
  for (const char *schemes : {"ddtSchemes", "gradSchemes", "divSchemes", "laplacianSchemes", "interpolationSchemes", "snGradSchemes"})
    caseSchemes.sub(QLatin1String(schemes));
  // A transient case's step follows the fluids' Courant number and the solids' diffusion
  // number (chtMultiRegionFoam's maxCo and maxDi)
  if (!context.steady && definition().adjustableTimeStep())
    context.caseFile(CaseFile::controlDict())
        .root.set(QStringLiteral("maxDi"), effective.caseValue(QStringLiteral("time/maxDi"), 10).toDouble());
  return {};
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
