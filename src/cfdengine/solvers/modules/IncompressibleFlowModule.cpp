#include "IncompressibleFlowModule.h"

#include "../ForkAdapter.h"

QList<Issue> IncompressibleFlowModule::contribute(const ModuleContext &context) const {
  const EffectiveRegion &region = context.region;
  const IForkAdapter &adapter = context.adapter;
  // A single fluid: its viscosity, and its momentum's schemes (VoF writes its phases')
  if (!region.materialName.isEmpty()) {
    context.file(adapter.name(ForkName::TransportDict))
        .root.set(QStringLiteral("nu"), region.material.value(QStringLiteral("nu")).toDouble());
    context.schemes()
        .sub(QStringLiteral("divSchemes"))
        .set(QStringLiteral("div(phi,U)"), context.convectionScheme(QStringLiteral("Gauss linearUpwind grad(U)")))
        .set(QStringLiteral("div((nuEff*dev2(T(grad(U)))))"), QStringLiteral("Gauss linear"));
  }

  if (region.hasField(QStringLiteral("p"))) {
    context.linearSolver(QStringLiteral("p"))
        .set(QStringLiteral("solver"), QStringLiteral("GAMG"))
        .set(QStringLiteral("tolerance"), 1e-06)
        .set(QStringLiteral("relTol"), 0.1)
        .set(QStringLiteral("smoother"), QStringLiteral("GaussSeidel"));
    if (adapter.supports(QStringLiteral("fvSolution:pcorr")))
      context.linearSolver(QStringLiteral("pcorr"))
          .set(QStringLiteral("solver"), QStringLiteral("GAMG"))
          .set(QStringLiteral("tolerance"), 1e-06)
          .set(QStringLiteral("relTol"), 0)
          .set(QStringLiteral("smoother"), QStringLiteral("GaussSeidel"));
  }
  context.linearSolver(QStringLiteral("U"))
      .set(QStringLiteral("solver"), QStringLiteral("smoothSolver"))
      .set(QStringLiteral("smoother"), QStringLiteral("symGaussSeidel"))
      .set(QStringLiteral("tolerance"), 1e-05)
      .set(QStringLiteral("relTol"), 0.1);
  return {};
}
