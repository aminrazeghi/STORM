#ifndef SOLIDENERGYMODULE_H
#define SOLIDENERGYMODULE_H

#include "../IPhysicsModule.h"

/**
 * Conduction in a solid region: T, with the solid's thermophysical properties.
 * Its fields and boundary conditions are known; generating its files is not
 * implemented yet, so contribute() reports that.
 */
class SolidEnergyModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("solidEnergy"); }
  QVector<FieldSpec> fields(const Region &region) const override;
  QStringList uiSections() const override;
  QStringList bcTypes(const QString &field) const override;
  QList<Issue> validate(const CaseModel &) const override { return {}; }
  QList<Issue> contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                          const IForkAdapter &adapter) const override;
};

#endif // !SOLIDENERGYMODULE_H
