#include "RheologyModule.h"

#include "../ForkAdapter.h"
#include "FieldFile.h"

QStringList RheologyModule::models() {
  return {QStringLiteral("Newtonian"), QStringLiteral("powerLaw"), QStringLiteral("CrossPowerLaw"),
          QStringLiteral("BirdCarreau"), QStringLiteral("HerschelBulkley"), QStringLiteral("Casson")};
}

QString RheologyModule::model(const Region &region) {
  return region.value(QStringLiteral("rheology.model"), QStringLiteral("Newtonian")).toString();
}

QMap<QString, QString> RheologyModule::facetTags(const Region &region) const {
  return {{QStringLiteral("rheology"),
           model(region) == QLatin1String("Newtonian") ? QStringLiteral("newtonian") : QStringLiteral("non-newtonian")}};
}

QList<Issue> RheologyModule::validate(const CaseModel &model) const {
  QList<Issue> issues;
  for (const Region &region : model.regions) {
    if (region.type == QLatin1String("fluid") && !models().contains(RheologyModule::model(region)))
      issues << Issue::error(QStringLiteral("Unknown viscosity model: %1").arg(RheologyModule::model(region)),
                             QStringLiteral("rheology.model"));
  }
  return issues;
}

QList<Issue> RheologyModule::contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                                        const IForkAdapter &adapter) const {
  if (RheologyModule::model(region) != QLatin1String("Newtonian"))
    return {Issue::notImplemented(QStringLiteral("non-Newtonian viscosity (%1)").arg(RheologyModule::model(region)))};
  // Only where the flow module put nu: a compressible solver's viscosity is in its thermophysical properties
  const QString path = regionFile(model, region, adapter.name(ForkName::TransportDict));
  if (builder.contains(path))
    builder.file(path).root.set(adapter.name(ForkName::ViscosityModelKey), adapter.name(ForkName::NewtonianViscosity));
  return {};
}
