#ifndef MULTIPHASEEULERMODULE_H
#define MULTIPHASEEULERMODULE_H

#include "../IPhysicsModule.h"

/**
 * Interpenetrating phases, each with its own fraction, velocity, and temperature
 * (multiphaseEuler.phases, default air and water), and the interphase drag, lift, and heat transfer models.
 * Its fields and boundary conditions are known; generating its files is not
 * implemented yet, so contribute() reports that.
 */
class MultiphaseEulerModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("multiphaseEuler"); }
  QVector<FieldSpec> fields(const Region &region) const override;
  QStringList uiSections() const override;
  QStringList bcTypes(const QString &field) const override;
  QList<Issue> validate(const CaseModel &) const override { return {}; }
  QList<Issue> contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                          const IForkAdapter &adapter) const override;
};

#endif // !MULTIPHASEEULERMODULE_H
