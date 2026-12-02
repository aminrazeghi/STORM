#include "SolidThermoModule.h"

#include "../ForkAdapter.h"
#include "SolidEnergyModule.h"

QList<Issue> SolidThermoModule::validate(const EffectiveRegion &region) const {
  // The same properties as heat conduction alone
  return SolidEnergyModule().validate(region);
}

QList<Issue> SolidThermoModule::contribute(const ModuleContext &context) const {
  const IForkAdapter &adapter = context.adapter;
  if (adapter.forkKey() != QLatin1String("esi"))
    return {Issue::notImplemented(QStringLiteral("a solid region on this OpenFOAM (constSolidThermo, solving e)"))};
  const QJsonObject &material = context.region.material;
  DictNode &properties = context.file(adapter.name(ForkName::ThermophysicalPropertiesDict)).root;
  properties.sub(QStringLiteral("thermoType"))
      .set(QStringLiteral("type"), QStringLiteral("heSolidThermo"))
      .set(QStringLiteral("mixture"), QStringLiteral("pureMixture"))
      .set(QStringLiteral("transport"), QStringLiteral("constIso"))
      .set(QStringLiteral("thermo"), QStringLiteral("hConst"))
      .set(QStringLiteral("equationOfState"), QStringLiteral("rhoConst"))
      .set(QStringLiteral("specie"), QStringLiteral("specie"))
      .set(QStringLiteral("energy"), QStringLiteral("sensibleEnthalpy"));
  DictNode &mixture = properties.sub(QStringLiteral("mixture"));
  // A solid's molar mass enters nothing it solves; the tutorials give one anyway
  mixture.sub(QStringLiteral("specie")).set(QStringLiteral("molWeight"), material.value(QStringLiteral("molWeight")).toDouble(50));
  mixture.sub(QStringLiteral("transport")).set(QStringLiteral("kappa"), material.value(QStringLiteral("kappa")).toDouble());
  mixture.sub(QStringLiteral("thermodynamics"))
      .set(QStringLiteral("Hf"), 0)
      .set(QStringLiteral("Sf"), 0)
      .set(QStringLiteral("Cp"), material.value(QStringLiteral("Cp")).toDouble());
  mixture.sub(QStringLiteral("equationOfState")).set(QStringLiteral("rho"), material.value(QStringLiteral("rho")).toDouble());

  // h, as snappyMultiRegionHeater's solids solve it
  context.linearSolver(QStringLiteral("h"))
      .set(QStringLiteral("solver"), QStringLiteral("GAMG"))
      .set(QStringLiteral("smoother"), QStringLiteral("GaussSeidel"))
      .set(QStringLiteral("tolerance"), 1e-06)
      .set(QStringLiteral("relTol"), context.steady ? 0.1 : 0.0);
  return {};
}
