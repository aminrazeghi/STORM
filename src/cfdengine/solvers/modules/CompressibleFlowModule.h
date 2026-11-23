#ifndef COMPRESSIBLEFLOWMODULE_H
#define COMPRESSIBLEFLOWMODULE_H

#include "../IPhysicsModule.h"

#include <QStringList>

/**
 * Variable-density flow of one fluid: U, the absolute pressure, and T, with the
 * thermophysical properties of the region's material. Written for a buoyant region
 * (with the gravity module: buoyantSimpleFoam, buoyantPimpleFoam, and Foundation's
 * fluid module), as the tutorials of both forks have it: heRhoThermo of one specie
 * with constant transport, hConst, sensible enthalpy, and a perfect gas or Boussinesq
 * density. Without gravity (rhoSimpleFoam, rhoPimpleFoam, rhoCentralFoam) it writes
 * nothing yet.
 */
class CompressibleFlowModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("compressibleFlow"); }
  QList<Issue> validate(const EffectiveRegion &region) const override;
  QList<Issue> contribute(const ModuleContext &context) const override;

  // The material's properties an equation of state reads, as the thermophysical
  // properties write them; empty for one Ryujin does not write
  static QStringList materialProperties(const QString &equationOfState);
};

#endif // !COMPRESSIBLEFLOWMODULE_H
