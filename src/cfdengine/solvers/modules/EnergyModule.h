#ifndef ENERGYMODULE_H
#define ENERGYMODULE_H

#include "../IPhysicsModule.h"

/**
 * Heat transfer: T, and alphat when the flow is turbulent.
 * Its fields and boundary conditions are known; generating its files is not
 * implemented yet, so contribute() reports that.
 */
class EnergyModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("energy"); }
  QVector<FieldSpec> fields(const Region &region) const override;
  QStringList uiSections() const override;
  QStringList bcTypes(const QString &field) const override;
  QList<Issue> validate(const CaseModel &) const override { return {}; }
  QList<Issue> contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                          const IForkAdapter &adapter) const override;
};

#endif // !ENERGYMODULE_H
