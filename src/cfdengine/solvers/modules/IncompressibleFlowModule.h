#ifndef INCOMPRESSIBLEFLOWMODULE_H
#define INCOMPRESSIBLEFLOWMODULE_H

#include "../IPhysicsModule.h"

/**
 * Constant-density flow: U and kinematic p, and the kinematic viscosity nu in the
 * fork's transport or physical properties. Settings: "incompressibleFlow.nu" (m²/s)
 * and "incompressibleFlow.inletVelocity" ("(10 0 0)").
 */
class IncompressibleFlowModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("incompressibleFlow"); }
  QVector<FieldSpec> fields(const Region &region) const override;
  QStringList uiSections() const override;
  QStringList bcTypes(const QString &field) const override;
  QList<Issue> validate(const CaseModel &model) const override;
  QList<Issue> contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                          const IForkAdapter &adapter) const override;

  static double nu(const Region &region);
  static QString inletVelocity(const Region &region);
};

#endif // !INCOMPRESSIBLEFLOWMODULE_H
