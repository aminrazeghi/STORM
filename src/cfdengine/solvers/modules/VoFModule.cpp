#include "VoFModule.h"

QStringList VoFModule::phases(const Region &region) {
  return region.value(QStringLiteral("vof.phases"), QStringList{QStringLiteral("water"), QStringLiteral("air")}).toStringList();
}

QList<Command> VoFModule::preSteps(const Region &) const {
  // Places the phases from system/setFieldsDict
  return {{QStringLiteral("setFields"), {}, {}, false}};
}

QVector<FieldSpec> VoFModule::fields(const Region &region) const {
  QVector<FieldSpec> list;
  const QStringList phaseNames = phases(region);
  // Two phases need one fraction; N phases need all N
  const int count = phaseNames.size() == 2 ? 1 : phaseNames.size();
  for (int i = 0; i < count; ++i)
    list.append({QStringLiteral("alpha.") + phaseNames[i], QStringLiteral("volScalarField"), QStringLiteral("[0 0 0 0 0 0 0]")});
  return list;
}

QStringList VoFModule::uiSections() const { return {QStringLiteral("phases"), QStringLiteral("surfaceTension"), QStringLiteral("initialPhases")}; }

QStringList VoFModule::bcTypes(const QString &field) const {
  if (field.startsWith(QLatin1String("alpha.")))
    return {QStringLiteral("zeroGradient"), QStringLiteral("fixedValue"), QStringLiteral("inletOutlet"), QStringLiteral("variableHeightFlowRate"),
            QStringLiteral("constantAlphaContactAngle"), QStringLiteral("symmetry"), QStringLiteral("empty")};
  return {};
}

QList<Issue> VoFModule::contribute(const CaseModel &, const Region &, DictBuilder &, const IForkAdapter &) const {
  return {Issue::notImplemented(QStringLiteral("volume of fluid (phases, surface tension, setFields)"))};
}
