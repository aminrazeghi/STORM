#ifndef VOFMODULE_H
#define VOFMODULE_H

#include "../IPhysicsModule.h"

/**
 * Interface capturing: alpha.<phase> for each phase but the last of two, which takes the rest;
 * the phases (vof.phases, default water and air), their surface tension, and setFields to place them.
 * Its fields and boundary conditions are known; generating its files is not
 * implemented yet, so contribute() reports that.
 */
class VoFModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("vof"); }
  QVector<FieldSpec> fields(const Region &region) const override;
  QStringList uiSections() const override;
  QStringList bcTypes(const QString &field) const override;
  QList<Issue> validate(const CaseModel &) const override { return {}; }
  QList<Issue> contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                          const IForkAdapter &adapter) const override;
  QStringList replacedFields(const Region &) const override { return {QStringLiteral("p")}; }
  QList<Command> preSteps(const Region &region) const override;

  static QStringList phases(const Region &region);
};

#endif // !VOFMODULE_H
