#ifndef DRIFTFLUXMODULE_H
#define DRIFTFLUXMODULE_H

#include "../IPhysicsModule.h"

/**
 * A dispersed phase settling through a continuous one: alpha.<dispersed phase> (driftFlux.phase,
 * default sludge), with its relative-velocity and mixture-viscosity models (plastic, BinghamPlastic, slurry).
 * Its fields and boundary conditions are known; generating its files is not
 * implemented yet, so contribute() reports that.
 */
class DriftFluxModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("driftFlux"); }
  QVector<FieldSpec> fields(const Region &region) const override;
  QStringList uiSections() const override;
  QStringList bcTypes(const QString &field) const override;
  QList<Issue> validate(const CaseModel &) const override { return {}; }
  QList<Issue> contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                          const IForkAdapter &adapter) const override;
  QStringList replacedFields(const Region &) const override { return {QStringLiteral("p")}; }
};

#endif // !DRIFTFLUXMODULE_H
