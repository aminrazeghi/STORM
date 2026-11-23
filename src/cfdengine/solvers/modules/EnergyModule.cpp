#include "EnergyModule.h"

QList<Issue> EnergyModule::contribute(const ModuleContext &context) const {
  const QString h = context.region.equationOf(QStringLiteral("T"));
  // Upwind, bounded when steady: buoyantCavity bounds it, and hotRoom has Gauss upwind
  context.schemes()
      .sub(QStringLiteral("divSchemes"))
      .set(QStringLiteral("div(phi,%1)").arg(h), context.convectionScheme(QStringLiteral("Gauss upwind")));
  context.linearSolver(h)
      .set(QStringLiteral("solver"), QStringLiteral("PBiCGStab"))
      .set(QStringLiteral("preconditioner"), QStringLiteral("DILU"))
      .set(QStringLiteral("tolerance"), 1e-06)
      .set(QStringLiteral("relTol"), 0.1)
      .set(QStringLiteral("maxIter"), 100);
  if (context.steady)
    context.solution().sub(QStringLiteral("relaxationFactors")).sub(QStringLiteral("equations")).set(h, 0.3);
  return {};
}
