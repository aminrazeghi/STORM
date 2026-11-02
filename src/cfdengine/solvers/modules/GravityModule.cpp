#include "GravityModule.h"

QVector<FieldSpec> GravityModule::fields(const Region &) const {
  return {{QStringLiteral("p_rgh"), QStringLiteral("volScalarField"), QStringLiteral("[1 -1 -2 0 0 0 0]")}};
}

QStringList GravityModule::uiSections() const { return {QStringLiteral("gravity")}; }

QStringList GravityModule::bcTypes(const QString &field) const {
  if (field == QLatin1String("p_rgh"))
    return {QStringLiteral("fixedFluxPressure"), QStringLiteral("fixedValue"), QStringLiteral("prghPressure"), QStringLiteral("prghTotalPressure"),
            QStringLiteral("zeroGradient"), QStringLiteral("symmetry"), QStringLiteral("empty")};
  return {};
}

QList<Issue> GravityModule::contribute(const CaseModel &, const Region &, DictBuilder &, const IForkAdapter &) const {
  return {Issue::notImplemented(QStringLiteral("gravity (constant/g and p_rgh)"))};
}
