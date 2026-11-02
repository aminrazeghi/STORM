#include "MultiphaseEulerModule.h"

QVector<FieldSpec> MultiphaseEulerModule::fields(const Region &region) const {
  QVector<FieldSpec> list;
  const QStringList phases = region.value(QStringLiteral("multiphaseEuler.phases"), QStringList{QStringLiteral("air"), QStringLiteral("water")}).toStringList();
  for (const QString &phase : phases) {
    list.append({QStringLiteral("alpha.") + phase, QStringLiteral("volScalarField"), QStringLiteral("[0 0 0 0 0 0 0]")});
    list.append({QStringLiteral("U.") + phase, QStringLiteral("volVectorField"), QStringLiteral("[0 1 -1 0 0 0 0]")});
    list.append({QStringLiteral("T.") + phase, QStringLiteral("volScalarField"), QStringLiteral("[0 0 0 1 0 0 0]")});
  }
  list.append({QStringLiteral("p"), QStringLiteral("volScalarField"), QStringLiteral("[1 -1 -2 0 0 0 0]")});
  return list;
}

QStringList MultiphaseEulerModule::uiSections() const { return {QStringLiteral("phases"), QStringLiteral("interphaseModels")}; }

QStringList MultiphaseEulerModule::bcTypes(const QString &field) const {
  if (field.startsWith(QLatin1String("alpha.")) || field.startsWith(QLatin1String("T.")))
    return {QStringLiteral("fixedValue"), QStringLiteral("zeroGradient"), QStringLiteral("inletOutlet"), QStringLiteral("symmetry"), QStringLiteral("empty")};
  if (field.startsWith(QLatin1String("U.")))
    return {QStringLiteral("fixedValue"), QStringLiteral("noSlip"), QStringLiteral("slip"), QStringLiteral("pressureInletOutletVelocity"),
            QStringLiteral("symmetry"), QStringLiteral("empty")};
  if (field == QLatin1String("p"))
    return {QStringLiteral("calculated"), QStringLiteral("symmetry"), QStringLiteral("empty")};
  return {};
}

QList<Issue> MultiphaseEulerModule::contribute(const CaseModel &, const Region &, DictBuilder &, const IForkAdapter &) const {
  return {Issue::notImplemented(QStringLiteral("Euler-Euler phases (per-phase fields and interphase models)"))};
}
