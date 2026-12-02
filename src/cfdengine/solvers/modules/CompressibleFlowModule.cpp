#include "CompressibleFlowModule.h"

#include "../ForkAdapter.h"
#include "../scope/ScopePath.h"

namespace {

const QString kGravity = QStringLiteral("gravity");

// The universal gas constant in J/(kmol K), as OpenFOAM's thermophysicalConstants
constexpr double kGasConstant = 8314.47;

bool written(const EffectiveRegion &region) { return region.hasModule(kGravity) && !region.materialName.isEmpty(); }

QString equationOfState(const EffectiveRegion &region) {
  return region.option(QStringLiteral("compressibleFlow"), QStringLiteral("equationOfState")).toString();
}

double number(const QJsonObject &object, const QString &key) { return object.value(key).toDouble(); }

// The lowest and highest temperature the case starts with or fixes on a patch
std::pair<double, double> temperatureRange(const EffectiveRegion &region) {
  const EffectiveField *t = region.field(QStringLiteral("T"));
  double low = t ? t->internal.toDouble() : 0;
  double high = low;
  for (const EffectivePatch &patch : region.patches) {
    const auto bc = patch.bcs.constFind(QStringLiteral("T"));
    if (bc == patch.bcs.cend() || bc->constrains != QLatin1String("value"))
      continue;
    const QJsonValue value = bc->params.value(QStringLiteral("value"));
    if (!value.isDouble())
      continue;
    low = std::min(low, value.toDouble());
    high = std::max(high, value.toDouble());
  }
  return {low, high};
}

} // namespace

QStringList CompressibleFlowModule::materialProperties(const QString &equationOfState) {
  const QStringList common = {QStringLiteral("molWeight"), QStringLiteral("Cp"), QStringLiteral("mu"), QStringLiteral("Pr"),
                              QStringLiteral("Hf")};
  if (equationOfState == QLatin1String("perfectGas"))
    return common;
  if (equationOfState == QLatin1String("Boussinesq"))
    return common + QStringList{QStringLiteral("rho0"), QStringLiteral("T0"), QStringLiteral("beta")};
  if (equationOfState == QLatin1String("rhoConst"))
    return common + QStringList{QStringLiteral("rho0")};
  return {};
}

QList<Issue> CompressibleFlowModule::validate(const EffectiveRegion &region) const {
  if (!written(region))
    return {};
  QList<Issue> issues;
  const QString eos = equationOfState(region);
  const QStringList keys = materialProperties(eos);
  const QString materialPath = ScopePath::region(region.name) + QStringLiteral("/material");
  if (keys.isEmpty())
    return {Issue::error(QStringLiteral("Unknown equation of state %1.").arg(eos),
                         ScopePath::moduleOption(region.name, id(), QStringLiteral("equationOfState")))};

  // Every property the thermophysical properties read, above 0 but the heat of formation
  for (const QString &key : keys) {
    const QJsonValue value = region.material.value(key);
    if (!value.isDouble())
      issues << Issue::error(QStringLiteral("The material %1 has no %2, which the %3 density needs.")
                                 .arg(region.materialName, key,
                                      eos == QLatin1String("Boussinesq") ? eos
                                      : eos == QLatin1String("rhoConst") ? QStringLiteral("constant")
                                                                          : QStringLiteral("perfect gas")),
                             materialPath);
    else if (key != QLatin1String("Hf") && value.toDouble() <= 0)
      issues << Issue::error(QStringLiteral("The material %1's %2 must be above 0.").arg(region.materialName, key), materialPath);
  }
  if (hasErrors(issues))
    return issues;

  const EffectiveField *p = region.field(QStringLiteral("p"));
  const EffectiveField *t = region.field(QStringLiteral("T"));
  const double pressure = p ? p->internal.toDouble() : 0;
  const double temperature = t ? t->internal.toDouble() : 0;
  if (eos == QLatin1String("perfectGas")) {
    // A liquid as a perfect gas: water's density would come out about a thousandth of
    // what it is. The material's reference density says which it is
    const double rho0 = number(region.material, QStringLiteral("rho0"));
    if (rho0 > 0 && pressure > 0 && temperature > 0) {
      const double gas = pressure * number(region.material, QStringLiteral("molWeight")) / (kGasConstant * temperature);
      if (rho0 > 10 * gas || rho0 < gas / 10)
        issues << Issue::error(
            QStringLiteral("%1 is not a gas: as a perfect gas its density would be %2 kg/m³, not %3 kg/m³. Choose the Boussinesq "
                           "or constant density, or a gas.")
                .arg(region.materialName)
                .arg(gas, 0, 'g', 3)
                .arg(rho0, 0, 'g', 4),
            ScopePath::moduleOption(region.name, id(), QStringLiteral("equationOfState")));
    }
  } else {
    // Boussinesq holds while the density changes little
    const auto [low, high] = temperatureRange(region);
    const double change = number(region.material, QStringLiteral("beta")) * (high - low);
    if (change > 0.1)
      issues << Issue::warning(QStringLiteral("The temperatures differ by %1 K, so the Boussinesq density changes by %2%: it is "
                                              "accurate only for small changes. Consider a perfect gas.")
                                   .arg(high - low, 0, 'g', 4)
                                   .arg(100 * change, 0, 'f', 0),
                               ScopePath::moduleOption(region.name, id(), QStringLiteral("equationOfState")));
  }
  return issues;
}

QList<Issue> CompressibleFlowModule::contribute(const ModuleContext &context) const {
  const EffectiveRegion &region = context.region;
  const IForkAdapter &adapter = context.adapter;
  if (!region.hasModule(kGravity))
    return {Issue::notImplemented(QStringLiteral("compressible flow without gravity (thermophysical properties)"))};
  if (region.materialName.isEmpty())
    return {Issue::notImplemented(QStringLiteral("compressible flow of several phases"))};

  // As v2606 heatTransfer/buoyantSimpleFoam/buoyantCavity (perfectGas) and comfortHotRoom
  // (Boussinesq), and 12 fluid/buoyantCavity, in thermophysicalProperties or
  // physicalProperties. hConst with sensibleEnthalpy and either density is built in both
  // (12: forGases.H's forGasEqns)
  const QString eos = equationOfState(region);
  const QJsonObject &material = region.material;
  DictNode &properties = context.file(adapter.name(ForkName::ThermophysicalPropertiesDict)).root;
  properties.sub(QStringLiteral("thermoType"))
      .set(QStringLiteral("type"), QStringLiteral("heRhoThermo"))
      .set(QStringLiteral("mixture"), QStringLiteral("pureMixture"))
      .set(QStringLiteral("transport"), QStringLiteral("const"))
      .set(QStringLiteral("thermo"), QStringLiteral("hConst"))
      .set(QStringLiteral("equationOfState"), eos)
      .set(QStringLiteral("specie"), QStringLiteral("specie"))
      .set(QStringLiteral("energy"), QStringLiteral("sensibleEnthalpy"));
  DictNode &mixture = properties.sub(QStringLiteral("mixture"));
  mixture.sub(QStringLiteral("specie")).set(QStringLiteral("molWeight"), number(material, QStringLiteral("molWeight")));
  if (eos == QLatin1String("Boussinesq"))
    mixture.sub(QStringLiteral("equationOfState"))
        .set(QStringLiteral("rho0"), number(material, QStringLiteral("rho0")))
        .set(QStringLiteral("T0"), number(material, QStringLiteral("T0")))
        .set(QStringLiteral("beta"), number(material, QStringLiteral("beta")));
  // A liquid of constant density (water in a heat exchanger), as v2606's chtMultiRegion cases
  // take it: heRhoThermo, hConst, rhoConst
  if (eos == QLatin1String("rhoConst"))
    mixture.sub(QStringLiteral("equationOfState")).set(QStringLiteral("rho"), number(material, QStringLiteral("rho0")));
  mixture.sub(QStringLiteral("thermodynamics"))
      .set(QStringLiteral("Cp"), number(material, QStringLiteral("Cp")))
      .set(adapter.name(ForkName::HeatOfFormationKey), number(material, QStringLiteral("Hf")));
  mixture.sub(QStringLiteral("transport"))
      .set(QStringLiteral("mu"), number(material, QStringLiteral("mu")))
      .set(QStringLiteral("Pr"), number(material, QStringLiteral("Pr")));

  // Momentum and kinetic energy (K); the energy module writes h's
  context.schemes()
      .sub(QStringLiteral("divSchemes"))
      .set(QStringLiteral("div(phi,U)"), context.steady ? context.convectionScheme(QStringLiteral("Gauss upwind"))
                                                        : QStringLiteral("Gauss linearUpwind grad(U)"))
      .set(QStringLiteral("div(phi,K)"), context.steady ? context.convectionScheme(QStringLiteral("Gauss upwind")) : QStringLiteral("Gauss linear"))
      .set(QStringLiteral("div(((rho*nuEff)*dev2(T(grad(U)))))"), QStringLiteral("Gauss linear"));

  // p_rgh with GAMG as buoyantCavity has it, U and the turbulence fields as elsewhere
  context.linearSolver(QStringLiteral("p_rgh"))
      .set(QStringLiteral("solver"), QStringLiteral("GAMG"))
      .set(QStringLiteral("smoother"), QStringLiteral("DICGaussSeidel"))
      .set(QStringLiteral("tolerance"), 1e-07)
      .set(QStringLiteral("relTol"), 0.01)
      .set(QStringLiteral("maxIter"), 100);
  context.linearSolver(QStringLiteral("U"))
      .set(QStringLiteral("solver"), QStringLiteral("PBiCGStab"))
      .set(QStringLiteral("preconditioner"), QStringLiteral("DILU"))
      .set(QStringLiteral("tolerance"), 1e-06)
      .set(QStringLiteral("relTol"), 0.1)
      .set(QStringLiteral("maxIter"), 100);

  DictNode &solution = context.solution();
  if (context.steady) {
    // buoyantCavity's SIMPLE, the same in both forks: no momentum predictor, and lower
    // relaxation than an incompressible flow's (rho 1, p_rgh 0.7, U 0.3, turbulence 0.7)
    solution.sub(adapter.algorithmDict(QStringLiteral("simple"))).set(QStringLiteral("momentumPredictor"), QStringLiteral("no"));
    DictNode &relaxation = solution.sub(QStringLiteral("relaxationFactors"));
    relaxation.sub(QStringLiteral("fields")).set(QStringLiteral("rho"), 1).set(QStringLiteral("p_rgh"), 0.7);
    DictNode &equations = relaxation.sub(QStringLiteral("equations"));
    equations.set(QStringLiteral("U"), 0.3);
    for (const QString &field : {QStringLiteral("k"), QStringLiteral("epsilon"), QStringLiteral("omega"), QStringLiteral("nuTilda")}) {
      if (region.hasField(field))
        equations.set(field, 0.7);
    }
  } else {
    // hotRoom's, in both forks: the continuity equation's diagonal solve, and a momentum
    // predictor
    context.linearSolver(QStringLiteral("\"rho.*\""))
        .set(QStringLiteral("solver"), QStringLiteral("PCG"))
        .set(QStringLiteral("preconditioner"), QStringLiteral("DIC"))
        .set(QStringLiteral("tolerance"), 0)
        .set(QStringLiteral("relTol"), 0);
    solution.sub(adapter.algorithmDict(QStringLiteral("pimple"))).set(QStringLiteral("momentumPredictor"), QStringLiteral("yes"));
  }
  return {};
}
