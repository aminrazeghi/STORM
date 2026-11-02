#ifndef RHEOLOGYMODULE_H
#define RHEOLOGYMODULE_H

#include "../IPhysicsModule.h"

/**
 * The viscosity model, and only its entries: "rheology.model" is Newtonian (the
 * default), powerLaw, CrossPowerLaw, BirdCarreau, HerschelBulkley, or Casson. Which
 * solvers and forks offer non-Newtonian ones is in solvers.json and the fork adapter.
 */
class RheologyModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("rheology"); }
  QVector<FieldSpec> fields(const Region &) const override { return {}; }
  QStringList uiSections() const override { return {QStringLiteral("viscosityModel")}; }
  QStringList bcTypes(const QString &) const override { return {}; }
  QMap<QString, QString> facetTags(const Region &region) const override;
  QList<Issue> validate(const CaseModel &model) const override;
  QList<Issue> contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                          const IForkAdapter &adapter) const override;

  static QStringList models();
  static QString model(const Region &region);
};

#endif // !RHEOLOGYMODULE_H
