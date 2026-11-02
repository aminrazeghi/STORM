#include "CompressibleFlowModule.h"

QVector<FieldSpec> CompressibleFlowModule::fields(const Region &) const {
  return {{QStringLiteral("U"), QStringLiteral("volVectorField"), QStringLiteral("[0 1 -1 0 0 0 0]")},
          {QStringLiteral("p"), QStringLiteral("volScalarField"), QStringLiteral("[1 -1 -2 0 0 0 0]")},
          {QStringLiteral("T"), QStringLiteral("volScalarField"), QStringLiteral("[0 0 0 1 0 0 0]")}};
}

QStringList CompressibleFlowModule::uiSections() const { return {QStringLiteral("fluidProperties"), QStringLiteral("thermophysicalProperties"), QStringLiteral("boundaryConditions")}; }

QStringList CompressibleFlowModule::bcTypes(const QString &field) const {
  if (field == QLatin1String("U"))
    return {QStringLiteral("fixedValue"), QStringLiteral("zeroGradient"), QStringLiteral("noSlip"), QStringLiteral("inletOutlet"),
            QStringLiteral("pressureInletOutletVelocity"), QStringLiteral("flowRateInletVelocity"), QStringLiteral("symmetry"), QStringLiteral("empty")};
  if (field == QLatin1String("p"))
    return {QStringLiteral("fixedValue"), QStringLiteral("zeroGradient"), QStringLiteral("totalPressure"), QStringLiteral("calculated"),
            QStringLiteral("symmetry"), QStringLiteral("empty")};
  if (field == QLatin1String("T"))
    return {QStringLiteral("fixedValue"), QStringLiteral("zeroGradient"), QStringLiteral("inletOutlet"), QStringLiteral("fixedGradient"),
            QStringLiteral("symmetry"), QStringLiteral("empty")};
  return {};
}

QList<Issue> CompressibleFlowModule::contribute(const CaseModel &, const Region &, DictBuilder &, const IForkAdapter &) const {
  return {Issue::notImplemented(QStringLiteral("compressible flow (thermophysical properties)"))};
}
