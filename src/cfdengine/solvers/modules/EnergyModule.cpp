#include "EnergyModule.h"

QVector<FieldSpec> EnergyModule::fields(const Region &region) const {
  QVector<FieldSpec> list = {{QStringLiteral("T"), QStringLiteral("volScalarField"), QStringLiteral("[0 0 0 1 0 0 0]")}};
  if (region.value(QStringLiteral("turbulence.model"), QStringLiteral("kOmegaSST")).toString() != QLatin1String("laminar"))
    list.append({QStringLiteral("alphat"), QStringLiteral("volScalarField"), QStringLiteral("[1 -1 -1 0 0 0 0]")});
  return list;
}

QStringList EnergyModule::uiSections() const { return {QStringLiteral("heatTransfer")}; }

QStringList EnergyModule::bcTypes(const QString &field) const {
  if (field == QLatin1String("T"))
    return {QStringLiteral("fixedValue"), QStringLiteral("zeroGradient"), QStringLiteral("fixedGradient"), QStringLiteral("inletOutlet"),
            QStringLiteral("externalWallHeatFluxTemperature"), QStringLiteral("symmetry"), QStringLiteral("empty")};
  if (field == QLatin1String("alphat"))
    return {QStringLiteral("calculated"), QStringLiteral("compressible::alphatWallFunction"), QStringLiteral("compressible::alphatJayatillekeWallFunction"),
            QStringLiteral("symmetry"), QStringLiteral("empty")};
  return {};
}

QList<Issue> EnergyModule::contribute(const CaseModel &, const Region &, DictBuilder &, const IForkAdapter &) const {
  return {Issue::notImplemented(QStringLiteral("the energy equation (thermophysical transport)"))};
}
