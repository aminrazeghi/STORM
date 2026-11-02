#ifndef TURBULENCEMODULE_H
#define TURBULENCEMODULE_H

#include "../IPhysicsModule.h"

/**
 * Turbulence modelling, chosen at run time by every solver: "turbulence.model" is
 * laminar, kEpsilon, kOmegaSST (the default), SpalartAllmaras, or Smagorinsky (LES).
 * Inlet values: "turbulence.k", "turbulence.epsilon", "turbulence.omega", and
 * "turbulence.nuTilda".
 */
class TurbulenceModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("turbulence"); }
  QVector<FieldSpec> fields(const Region &region) const override;
  QStringList uiSections() const override;
  QStringList bcTypes(const QString &field) const override;
  QMap<QString, QString> facetTags(const Region &region) const override;
  QList<Issue> validate(const CaseModel &model) const override;
  QList<Issue> contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                          const IForkAdapter &adapter) const override;

  static QStringList models();
  static QString model(const Region &region);
  // "laminar", "rans", or "les": the turbulence facet's tag of a model
  static QString modelClass(const QString &model);
};

#endif // !TURBULENCEMODULE_H
