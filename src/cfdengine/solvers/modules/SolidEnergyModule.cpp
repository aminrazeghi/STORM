#include "SolidEnergyModule.h"

QVector<FieldSpec> SolidEnergyModule::fields(const Region &) const {
  return {{QStringLiteral("T"), QStringLiteral("volScalarField"), QStringLiteral("[0 0 0 1 0 0 0]")}};
}

QStringList SolidEnergyModule::uiSections() const { return {QStringLiteral("solidProperties")}; }

QStringList SolidEnergyModule::bcTypes(const QString &field) const {
  if (field == QLatin1String("T"))
    return {QStringLiteral("fixedValue"), QStringLiteral("zeroGradient"), QStringLiteral("fixedGradient"),
            QStringLiteral("externalWallHeatFluxTemperature"), QStringLiteral("symmetry"), QStringLiteral("empty")};
  return {};
}

QList<Issue> SolidEnergyModule::contribute(const CaseModel &, const Region &, DictBuilder &, const IForkAdapter &) const {
  return {Issue::notImplemented(QStringLiteral("heat conduction in a solid"))};
}
