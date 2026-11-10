#include "VoFModule.h"

#include "../ForkAdapter.h"
#include "../ICaseLayout.h"

QList<Issue> VoFModule::contribute(const ModuleContext &context) const {
  const EffectiveRegion &region = context.region;
  const IForkAdapter &adapter = context.adapter;
  const EffectiveCollection *phases = region.collection(QStringLiteral("phases"));
  if (!phases || phases->items.size() < 2)
    return {Issue::error(QStringLiteral("Volume of fluid needs two phases."))};
  if (phases->items.size() > 2)
    return {Issue::notImplemented(QStringLiteral("volume of fluid with more than two phases"))};
  const QStringList names = phases->itemNames();
  const double sigma = phases->pairs.value(phases->pairs.firstKey()).value(QStringLiteral("sigma")).toDouble();

  // ESI: transportProperties holds the phases, each one's transport, and sigma
  // (damBreak/damBreak); Foundation: phaseProperties holds the phases and sigma, and
  // physicalProperties.<phase> each one (damBreakLaminar)
  DictNode &phasesDict = context.file(adapter.name(ForkName::VoFPhasesDict)).root;
  phasesDict.set(QStringLiteral("phases"), QStringLiteral("(%1)").arg(names.join(QLatin1Char(' '))));
  const QString perPhase = adapter.name(ForkName::PhasePropertiesDict);
  for (const EffectiveItem &phase : phases->items) {
    DictNode &properties = perPhase.isEmpty() ? phasesDict.sub(phase.name)
                                              : context.file(perPhase + QLatin1Char('.') + phase.name).root;
    properties.set(adapter.name(ForkName::ViscosityModelKey), adapter.name(ForkName::NewtonianViscosity))
        .set(QStringLiteral("nu"), phase.material.value(QStringLiteral("nu")).toDouble())
        .set(QStringLiteral("rho"), phase.material.value(QStringLiteral("rho")).toDouble());
  }
  phasesDict.set(QStringLiteral("sigma"), sigma);

  DictNode &div = context.schemes().sub(QStringLiteral("divSchemes"));
  div.set(QStringLiteral("div(rhoPhi,U)"), QStringLiteral("Gauss linearUpwind grad(U)"));
  if (adapter.supports(QStringLiteral("vof:interfaceCompression"))) {
    div.set(QStringLiteral("div(phi,alpha)"), QStringLiteral("Gauss interfaceCompression vanLeer 1"));
  } else {
    div.set(QStringLiteral("div(phi,alpha)"), QStringLiteral("Gauss vanLeer"));
    div.set(QStringLiteral("div(phirb,alpha)"), QStringLiteral("Gauss linear"));
  }
  div.set(QStringLiteral("div(((rho*nuEff)*dev2(T(grad(U)))))"), QStringLiteral("Gauss linear"));

  // The fraction of the first phase, by MULES, and the pressure, as damBreak solves them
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
  context.linearSolver(QStringLiteral("\"pcorr.*\""))
      .set(QStringLiteral("solver"), QStringLiteral("PCG"))
      .set(QStringLiteral("preconditioner"), QStringLiteral("DIC"))
      .set(QStringLiteral("tolerance"), 1e-05)
      .set(QStringLiteral("relTol"), 0);
  context.linearSolver(QStringLiteral("p_rgh"))
      .set(QStringLiteral("solver"), QStringLiteral("PCG"))
      .set(QStringLiteral("preconditioner"), QStringLiteral("DIC"))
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
      .set(QStringLiteral("nCorrectors"), 3);
  context.caseFile(CaseFile::controlDict()).root.set(QStringLiteral("maxAlphaCo"), 1).set(QStringLiteral("maxDeltaT"), 1);
  return {};
}
