#include "VoFModule.h"

#include "RheologyModule.h"

#include "../ForkAdapter.h"
#include "../ICaseLayout.h"
#include "../scope/ScopePath.h"

namespace {

// The phases' surface tension, "(a b) sigma" for each pair, in the phases' order
QStringList sigmaLines(const EffectiveCollection &phases) {
  QStringList lines;
  const QStringList names = phases.itemNames();
  for (int i = 0; i < names.size(); ++i) {
    for (int j = i + 1; j < names.size(); ++j)
      lines << QStringLiteral("(%1 %2) %3")
                   .arg(names[i], names[j])
                   .arg(phases.pairs.value(ScopePath::pairKey(names[i], names[j])).value(QStringLiteral("sigma")).toDouble());
  }
  return lines;
}

} // namespace

QList<Issue> VoFModule::validate(const EffectiveRegion &region) const {
  QList<Issue> issues;
  const EffectiveCollection *phases = region.collection(QStringLiteral("phases"));
  if (!phases)
    return issues;
  // What an opening lets back in is the last phase (the Atmosphere preset's gasFraction): it
  // should be the gas, the lightest, or the opening floods the domain with a liquid
  if (phases->items.size() >= 2) {
    const EffectiveItem &last = phases->items.last();
    const double lastDensity = last.material.value(QStringLiteral("rho")).toDouble();
    const EffectiveItem *lighter = nullptr;
    for (const EffectiveItem &phase : phases->items) {
      const double density = phase.material.value(QStringLiteral("rho")).toDouble();
      if (&phase != &last && density > 0 && density < lastDensity && (!lighter || density < lighter->material.value(QStringLiteral("rho")).toDouble()))
        lighter = &phase;
    }
    QString opening;
    for (const EffectivePatch &patch : region.patches) {
      if (patch.role == QLatin1String("opening")) {
        opening = patch.name;
        break;
      }
    }
    if (lighter && !opening.isEmpty())
      issues << Issue::warning(QStringLiteral("%1 lets the last phase, %2 (%3 kg/m³), back in, but %4 (%5 kg/m³) is lighter: put the gas "
                                              "last in Physics → Phases, or the opening lets a liquid in.")
                                   .arg(opening, last.name)
                                   .arg(lastDensity)
                                   .arg(lighter->name)
                                   .arg(lighter->material.value(QStringLiteral("rho")).toDouble()),
                               ScopePath::region(region.name) + QStringLiteral("/phases"));
  }
  // Every pair's surface tension: both forks' solvers stop without one (v2606
  // multiphaseMixture::surfaceTensionForce, 12 incompressibleMultiphaseVoFMixture)
  for (auto it = phases->pairs.cbegin(); it != phases->pairs.cend(); ++it) {
    const QJsonValue sigma = it.value().value(QStringLiteral("sigma"));
    if (!sigma.isDouble() || sigma.toDouble() < 0)
      issues << Issue::error(QStringLiteral("The surface tension between %1 must be a number of at least 0 N/m.")
                                 .arg(QString(it.key()).replace(QLatin1Char('+'), QStringLiteral(" and "))),
                             ScopePath::region(region.name) + QStringLiteral("/pairs/phases/") + it.key() + QStringLiteral("/sigma"));
  }
  return issues;
}

QList<Issue> VoFModule::contribute(const ModuleContext &context) const {
  const EffectiveRegion &region = context.region;
  const IForkAdapter &adapter = context.adapter;
  const EffectiveCollection *phases = region.collection(QStringLiteral("phases"));
  if (!phases || phases->items.size() < 2)
    return {Issue::error(QStringLiteral("Volume of fluid needs two phases."))};
  const QStringList names = phases->itemNames();
  // interFoam solves the first phase's fraction, the second being its complement;
  // multiphaseInterFoam solves every phase's (its blueprint gives each a field)
  const bool everyFraction = region.hasField(QStringLiteral("alpha.") + names.last());
  if (!everyFraction && names.size() > 2)
    return {Issue::error(QStringLiteral("Two-phase volume of fluid takes two phases; %1 has %2.").arg(region.name).arg(names.size()))};

  const QString perPhase = adapter.name(ForkName::PhasePropertiesDict);
  DictNode &phasesDict = context.file(adapter.name(ForkName::VoFPhasesDict)).root;
  // Each phase's viscosity model, its own (ESI's transportModel and <model>Coeffs, as a
  // single fluid's; Foundation's VoF has none per phase, so its phases are Newtonian, the
  // interpreter offering nothing else there)
  QList<Issue> issues;
  const auto writeTransport = [&](const EffectiveItem &phase, DictNode &properties) {
    const QString model = phase.values.value(QStringLiteral("viscosity")).toString(QStringLiteral("Newtonian"));
    issues << RheologyModule::check(model, phase.material, phase.materialName.isEmpty() ? phase.name : phase.materialName,
                                    ScopePath::item(region.name, QStringLiteral("phases"), phase.name) + QStringLiteral("/material"));
    if (model == QLatin1String("Newtonian")) {
      properties.set(adapter.name(ForkName::ViscosityModelKey), adapter.name(ForkName::NewtonianViscosity))
          .set(QStringLiteral("nu"), phase.material.value(QStringLiteral("nu")).toDouble());
    } else {
      RheologyModule::writeEsiModel(properties, model, phase.material);
    }
    properties.set(QStringLiteral("rho"), phase.material.value(QStringLiteral("rho")).toDouble());
  };
  if (!everyFraction) {
    // ESI: transportProperties holds the phases, each one's transport, and sigma
    // (damBreak/damBreak); Foundation: phaseProperties holds the phases and sigma, and
    // physicalProperties.<phase> each one (damBreakLaminar)
    phasesDict.set(QStringLiteral("phases"), QStringLiteral("(%1)").arg(names.join(QLatin1Char(' '))));
    for (const EffectiveItem &phase : phases->items)
      writeTransport(phase, perPhase.isEmpty() ? phasesDict.sub(phase.name) : context.file(perPhase + QLatin1Char('.') + phase.name).root);
    phasesDict.set(QStringLiteral("sigma"), phases->pairs.value(phases->pairs.firstKey()).value(QStringLiteral("sigma")).toDouble());
  } else {
    // ESI: transportProperties' phases is a list of each phase's transport, and sigmas
    // every pair's (multiphaseInterFoam/laminar/damBreak4phase); Foundation: phaseProperties
    // names the phases and has sigmas, and physicalProperties.<phase> each one
    // (incompressibleMultiphaseVoF/damBreak4phaseLaminar)
    if (perPhase.isEmpty()) {
      for (const EffectiveItem &phase : phases->items)
        writeTransport(phase, phasesDict.listItem(QStringLiteral("phases"), phase.name));
    } else {
      phasesDict.set(QStringLiteral("phases"), QStringLiteral("(%1)").arg(names.join(QLatin1Char(' '))));
      for (const EffectiveItem &phase : phases->items)
        writeTransport(phase, context.file(perPhase + QLatin1Char('.') + phase.name).root);
    }
    phasesDict.setList(QStringLiteral("sigmas"), sigmaLines(*phases));
  }

  DictNode &div = context.schemes().sub(QStringLiteral("divSchemes"));
  div.set(QStringLiteral("div(rhoPhi,U)"), QStringLiteral("Gauss linearUpwind grad(U)"));
  if (!everyFraction && adapter.supports(QStringLiteral("vof:interfaceCompression"))) {
    div.set(QStringLiteral("div(phi,alpha)"), QStringLiteral("Gauss interfaceCompression vanLeer 1"));
  } else {
    // Both forks' multiphase solvers compress by phirb (damBreak4phase)
    div.set(QStringLiteral("div(phi,alpha)"), QStringLiteral("Gauss vanLeer"));
    div.set(QStringLiteral("div(phirb,alpha)"), QStringLiteral("Gauss linear"));
  }
  div.set(QStringLiteral("div(((rho*nuEff)*dev2(T(grad(U)))))"), QStringLiteral("Gauss linear"));

  if (!everyFraction) {
    // The fraction of the first phase, by MULES, as damBreak solves it
    DictNode &alpha = context.linearSolver(QStringLiteral("\"alpha.%1.*\"").arg(names.first()));
    alpha.set(QStringLiteral("nAlphaCorr"), 2).set(QStringLiteral("nAlphaSubCycles"), 1);
    if (adapter.supports(QStringLiteral("vof:cAlpha")))
      alpha.set(QStringLiteral("cAlpha"), 1);
    alpha.set(QStringLiteral("MULESCorr"), QStringLiteral("yes"))
        .set(QStringLiteral("nLimiterIter"), 5)
        .set(QStringLiteral("solver"), QStringLiteral("smoothSolver"))
        .set(QStringLiteral("smoother"), QStringLiteral("symGaussSeidel"))
        .set(QStringLiteral("tolerance"), 1e-08)
        .set(QStringLiteral("relTol"), 0);
  } else {
    // Every fraction's controls, which both forks require (solverDict("alpha"):
    // nAlphaSubCycles and cAlpha), as damBreak4phase has them; no linear solver
    context.linearSolver(QStringLiteral("\"alpha.*\"")).set(QStringLiteral("nAlphaSubCycles"), 4).set(QStringLiteral("cAlpha"), 1);
  }
  // GAMG, as the steady solvers' p: the tutorials' PCG with DIC took about 930 iterations a
  // solve on a 1.6M-cell mesh, where GAMG takes 2 to 20 (v2606 damBreakWithObstacle's
  // p_rgh is GAMG too); on a tutorial's few thousand cells either is quick
  context.linearSolver(QStringLiteral("\"pcorr.*\""))
      .set(QStringLiteral("solver"), QStringLiteral("GAMG"))
      .set(QStringLiteral("smoother"), QStringLiteral("GaussSeidel"))
      .set(QStringLiteral("tolerance"), 1e-05)
      .set(QStringLiteral("relTol"), 0);
  context.linearSolver(QStringLiteral("p_rgh"))
      .set(QStringLiteral("solver"), QStringLiteral("GAMG"))
      .set(QStringLiteral("smoother"), QStringLiteral("GaussSeidel"))
      .set(QStringLiteral("tolerance"), 1e-07)
      .set(QStringLiteral("relTol"), 0.05);
  // damBreak's, in place of the single fluid's
  context.solution().sub(QStringLiteral("solvers")).remove(QStringLiteral("U"));
  context.linearSolver(QStringLiteral("U"))
      .set(QStringLiteral("solver"), QStringLiteral("smoothSolver"))
      .set(QStringLiteral("smoother"), QStringLiteral("symGaussSeidel"))
      .set(QStringLiteral("tolerance"), 1e-06)
      .set(QStringLiteral("relTol"), 0);

  // The family writes the rest of PIMPLE without replacing these
  context.solution()
      .sub(adapter.algorithmDict(QStringLiteral("pimple")))
      .set(QStringLiteral("momentumPredictor"), QStringLiteral("no"))
      .set(QStringLiteral("nCorrectors"), everyFraction ? 2 : 3);
  // Refinement at the interface, on one phase's fraction (the first's unless chosen):
  // interFoam's solved one, and for multiphaseInterFoam that phase's interfaces with every
  // other (one field, as dynamicRefineFvMesh and Foundation's refiner take)
  if (region.option(QStringLiteral("vof"), QStringLiteral("refineInterface")).toBool()) {
    QJsonObject options;
    for (const QString &key : {QStringLiteral("maxRefinement"), QStringLiteral("maxCells"), QStringLiteral("refineInterval"),
                               QStringLiteral("lowerRefineLevel"), QStringLiteral("upperRefineLevel"), QStringLiteral("nBufferLayers")})
      options.insert(key, region.option(QStringLiteral("vof"), key));
    // The phase chosen, if its fraction is solved; else the first's
    QString fraction = region.option(QStringLiteral("vof"), QStringLiteral("refinePhase")).toString();
    if (!region.hasField(fraction))
      fraction = QStringLiteral("alpha.") + names.first();
    // The fluxes ESI's solver keeps on faces, which dynamicRefineFvMesh must be told not to
    // map: interFoam's as damBreakWithObstacle's correctFluxes has them; multiphaseInterFoam's
    // mixture keeps phi and rhoPhi (multiphaseMixture.H), and the solver ghf
    const QStringList fluxes =
        everyFraction ? QStringList{QStringLiteral("phi"), QStringLiteral("rhoPhi"), QStringLiteral("ghf")}
                      : QStringList{QStringLiteral("phi"), QStringLiteral("nHatf"), QStringLiteral("rhoPhi"),
                                    QStringLiteral("alphaPhi0.") + names.first(), QStringLiteral("ghf"), QStringLiteral("alphaPhiUn")};
    adapter.writeRefinement(context.file(CaseFile::dynamicMeshDict()).root, fraction, options, fluxes);
  }

  // The interface's Courant number bounds the step as the flow's does (damBreak: 1), and
  // the step never grows past maxDeltaT; both are Run's controls
  context.caseFile(CaseFile::controlDict())
      .root.set(QStringLiteral("maxAlphaCo"), context.effective.caseValue(QStringLiteral("time/maxAlphaCo"), 1).toDouble())
      .set(QStringLiteral("maxDeltaT"), context.effective.caseValue(QStringLiteral("time/maxDeltaT"), 1).toDouble());
  return issues;
}
