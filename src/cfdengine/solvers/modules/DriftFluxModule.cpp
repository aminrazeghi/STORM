#include "DriftFluxModule.h"

QVector<FieldSpec> DriftFluxModule::fields(const Region &region) const {
  return {{QStringLiteral("alpha.") + region.value(QStringLiteral("driftFlux.phase"), QStringLiteral("sludge")).toString(),
           QStringLiteral("volScalarField"), QStringLiteral("[0 0 0 0 0 0 0]")}};
}

QStringList DriftFluxModule::uiSections() const { return {QStringLiteral("phases"), QStringLiteral("mixtureViscosity")}; }

QStringList DriftFluxModule::bcTypes(const QString &field) const {
  if (field.startsWith(QLatin1String("alpha.")))
    return {QStringLiteral("fixedValue"), QStringLiteral("zeroGradient"), QStringLiteral("inletOutlet"), QStringLiteral("symmetry"), QStringLiteral("empty")};
  return {};
}

QList<Issue> DriftFluxModule::contribute(const CaseModel &, const Region &, DictBuilder &, const IForkAdapter &) const {
  return {Issue::notImplemented(QStringLiteral("drift-flux mixtures (relative velocity and mixture viscosity)"))};
}
