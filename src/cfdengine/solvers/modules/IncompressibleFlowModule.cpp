#include "IncompressibleFlowModule.h"

#include "../ForkAdapter.h"
#include "FieldFile.h"

double IncompressibleFlowModule::nu(const Region &region) {
  return region.value(QStringLiteral("incompressibleFlow.nu"), 1e-05).toDouble();
}

QString IncompressibleFlowModule::inletVelocity(const Region &region) {
  return region.value(QStringLiteral("incompressibleFlow.inletVelocity"), QStringLiteral("(10 0 0)")).toString();
}

QVector<FieldSpec> IncompressibleFlowModule::fields(const Region &) const {
  return {{QStringLiteral("U"), QStringLiteral("volVectorField"), QStringLiteral("[0 1 -1 0 0 0 0]")},
          {QStringLiteral("p"), QStringLiteral("volScalarField"), QStringLiteral("[0 2 -2 0 0 0 0]")}};
}

QStringList IncompressibleFlowModule::uiSections() const {
  return {QStringLiteral("fluidProperties"), QStringLiteral("boundaryConditions")};
}

QStringList IncompressibleFlowModule::bcTypes(const QString &field) const {
  if (field == QLatin1String("U"))
    return {QStringLiteral("fixedValue"), QStringLiteral("zeroGradient"), QStringLiteral("noSlip"), QStringLiteral("slip"),
            QStringLiteral("inletOutlet"), QStringLiteral("pressureInletOutletVelocity"),
            QStringLiteral("flowRateInletVelocity"), QStringLiteral("symmetry"), QStringLiteral("empty")};
  if (field == QLatin1String("p"))
    return {QStringLiteral("fixedValue"), QStringLiteral("zeroGradient"), QStringLiteral("totalPressure"),
            QStringLiteral("fixedFluxPressure"), QStringLiteral("symmetry"), QStringLiteral("empty")};
  return {};
}

QList<Issue> IncompressibleFlowModule::validate(const CaseModel &model) const {
  QList<Issue> issues;
  for (const Region &region : model.regions) {
    if (region.type != QLatin1String("fluid"))
      continue;
    if (nu(region) <= 0)
      issues << Issue::error(QStringLiteral("The kinematic viscosity must be greater than zero."),
                             QStringLiteral("incompressibleFlow.nu"));
    if (region.patches.isEmpty())
      issues << Issue::error(QStringLiteral("The region %1 has no patches: generate the mesh first.").arg(region.name));
    else if (region.patchesOfType(QStringLiteral("inlet")).isEmpty())
      issues << Issue::warning(QStringLiteral("No patch is an inlet, so nothing drives the flow."));
    if (!region.patches.isEmpty() && !hasFixedPressure(region))
      issues << Issue::info(QStringLiteral("No outlet fixes the pressure, so a reference cell sets its level."));
  }
  return issues;
}

QList<Issue> IncompressibleFlowModule::contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                                                  const IForkAdapter &adapter) const {
  builder.file(regionFile(model, region, adapter.name(ForkName::TransportDict)), QStringLiteral("dictionary"),
               QStringLiteral("constant"))
      .root.set(QStringLiteral("nu"), nu(region));

  const QVector<FieldSpec> specs = fields(region);
  const QString velocity = inletVelocity(region);
  writeField(builder, model, region, specs[0], QStringLiteral("(0 0 0)"), [&](DictNode &bc, const BoundaryPatch &patch) {
    if (patch.type == QLatin1String("inlet")) {
      bc.set(QStringLiteral("type"), adapter.bcName(QStringLiteral("fixedValue")));
      bc.set(QStringLiteral("value"), QStringLiteral("uniform ") + velocity);
    } else if (patch.type == QLatin1String("wall")) {
      bc.set(QStringLiteral("type"), adapter.bcName(QStringLiteral("noSlip")));
    } else {
      bc.set(QStringLiteral("type"), adapter.bcName(QStringLiteral("zeroGradient")));
    }
  });
  writeField(builder, model, region, specs[1], QStringLiteral("0"), [&](DictNode &bc, const BoundaryPatch &patch) {
    if (patch.type == QLatin1String("outlet")) {
      bc.set(QStringLiteral("type"), adapter.bcName(QStringLiteral("fixedValue")));
      bc.set(QStringLiteral("value"), QStringLiteral("uniform 0"));
    } else {
      bc.set(QStringLiteral("type"), adapter.bcName(QStringLiteral("zeroGradient")));
    }
  });

  const bool steady = isSteadyCase(builder, model, region);
  DictNode &schemes = builder.file(regionFile(model, region, QStringLiteral("system/fvSchemes"))).root;
  schemes.sub(QStringLiteral("divSchemes"))
      .set(QStringLiteral("div(phi,U)"), convectionScheme(steady, QStringLiteral("Gauss linearUpwind grad(U)")))
      .set(QStringLiteral("div((nuEff*dev2(T(grad(U)))))"), QStringLiteral("Gauss linear"));

  linearSolver(builder, model, region, QStringLiteral("p"))
      .set(QStringLiteral("solver"), QStringLiteral("GAMG"))
      .set(QStringLiteral("tolerance"), 1e-06)
      .set(QStringLiteral("relTol"), 0.1)
      .set(QStringLiteral("smoother"), QStringLiteral("GaussSeidel"));
  if (adapter.supports(QStringLiteral("fvSolution:pcorr")))
    linearSolver(builder, model, region, QStringLiteral("pcorr"))
        .set(QStringLiteral("solver"), QStringLiteral("GAMG"))
        .set(QStringLiteral("tolerance"), 1e-06)
        .set(QStringLiteral("relTol"), 0)
        .set(QStringLiteral("smoother"), QStringLiteral("GaussSeidel"));
  linearSolver(builder, model, region, QStringLiteral("U"))
      .set(QStringLiteral("solver"), QStringLiteral("smoothSolver"))
      .set(QStringLiteral("smoother"), QStringLiteral("symGaussSeidel"))
      .set(QStringLiteral("tolerance"), 1e-05)
      .set(QStringLiteral("relTol"), 0.1);
  return {};
}
