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
        // Steady: first-order upwind, which a SIMPLE run converges with on most meshes
        .set(QStringLiteral("div(phi,U)"), context.steady ? context.convectionScheme(QStringLiteral("Gauss upwind"))
                                                          : QStringLiteral("Gauss linearUpwind grad(U)"))
        .set(QStringLiteral("div((nuEff*dev2(T(grad(U)))))"), QStringLiteral("Gauss linear"));
    // A solver with no turbulence or viscosity models to choose (icoFoam) is laminar and
    // Newtonian; where the fork's program still reads those models, they are written so
    if (adapter.supports(QStringLiteral("incompressibleFlow:laminarDefaults"))) {
      if (!region.hasModule(QStringLiteral("turbulence")))
        context.file(adapter.name(ForkName::MomentumTransportDict))
            .root.set(QStringLiteral("simulationType"), QStringLiteral("laminar"));
      if (!region.hasModule(QStringLiteral("rheology")))
        context.file(adapter.name(ForkName::TransportDict))
            .root.set(adapter.name(ForkName::ViscosityModelKey), adapter.name(ForkName::NewtonianViscosity));
    }
  }

  if (region.hasField(QStringLiteral("p"))) {
    context.linearSolver(QStringLiteral("p"))
        .set(QStringLiteral("solver"), QStringLiteral("GAMG"))
        .set(QStringLiteral("smoother"), QStringLiteral("GaussSeidel"))
        .set(QStringLiteral("tolerance"), 1e-06)
        .set(QStringLiteral("relTol"), 0.01)
        .set(QStringLiteral("maxIter"), 100)
        .set(QStringLiteral("cacheAgglomeration"), QStringLiteral("true"))
        .set(QStringLiteral("agglomerator"), QStringLiteral("faceAreaPair"))
        .set(QStringLiteral("nCellsInCoarsestLevel"), 10)
        .set(QStringLiteral("mergeLevels"), 1)
        .set(QStringLiteral("nPreSweeps"), 0)
        .set(QStringLiteral("nPostSweeps"), 1)
        .set(QStringLiteral("nFinestSweeps"), 2);
    if (adapter.supports(QStringLiteral("fvSolution:pcorr")))
      context.linearSolver(QStringLiteral("pcorr"))
          .set(QStringLiteral("solver"), QStringLiteral("GAMG"))
          .set(QStringLiteral("tolerance"), 1e-06)
          .set(QStringLiteral("relTol"), 0)
          .set(QStringLiteral("smoother"), QStringLiteral("GaussSeidel"));
  }
  context.linearSolver(QStringLiteral("U"))
      .set(QStringLiteral("solver"), QStringLiteral("PBiCGStab"))
      .set(QStringLiteral("preconditioner"), QStringLiteral("DILU"))
      .set(QStringLiteral("tolerance"), 1e-06)
      .set(QStringLiteral("relTol"), 0.1)
      .set(QStringLiteral("maxIter"), 100);
  return {};
}
