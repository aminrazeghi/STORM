#ifndef COMPRESSIBLEFLOWMODULE_H
#define COMPRESSIBLEFLOWMODULE_H

#include "../IPhysicsModule.h"

/**
 * Variable-density flow: U, absolute p, and T, with thermophysical properties.
 * Its fields and boundary conditions are known; generating its files is not
 * implemented yet, so contribute() reports that.
 */
class CompressibleFlowModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("compressibleFlow"); }
  QVector<FieldSpec> fields(const Region &region) const override;
  QStringList uiSections() const override;
  QStringList bcTypes(const QString &field) const override;
  QList<Issue> validate(const CaseModel &) const override { return {}; }
  QList<Issue> contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                          const IForkAdapter &adapter) const override;
};

#endif // !COMPRESSIBLEFLOWMODULE_H
