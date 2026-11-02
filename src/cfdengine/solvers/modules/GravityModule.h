#ifndef GRAVITYMODULE_H
#define GRAVITYMODULE_H

#include "../IPhysicsModule.h"

/**
 * Buoyancy: g in constant/g, and p_rgh. Setting g to zero turns it off without changing the solver.
 * Its fields and boundary conditions are known; generating its files is not
 * implemented yet, so contribute() reports that.
 */
class GravityModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("gravity"); }
  QVector<FieldSpec> fields(const Region &region) const override;
  QStringList uiSections() const override;
  QStringList bcTypes(const QString &field) const override;
  QList<Issue> validate(const CaseModel &) const override { return {}; }
  QList<Issue> contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                          const IForkAdapter &adapter) const override;
};

#endif // !GRAVITYMODULE_H
