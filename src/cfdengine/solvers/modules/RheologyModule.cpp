#include "RheologyModule.h"

#include "../DictBuilder.h"
#include "../ForkAdapter.h"
#include "../ICaseLayout.h"
#include "../scope/ScopePath.h"

namespace {

bool newtonian(const QString &model) { return model.isEmpty() || model == QLatin1String("Newtonian"); }

QString label(const QString &key) {
  static const QHash<QString, QString> kLabels = {
      {QStringLiteral("nu"), QStringLiteral("kinematic viscosity")},
      {QStringLiteral("K"), QStringLiteral("consistency")},
      {QStringLiteral("n"), QStringLiteral("power-law index")},
      {QStringLiteral("etaMin"), QStringLiteral("lowest viscosity")},
      {QStringLiteral("etaMax"), QStringLiteral("highest viscosity")},
      {QStringLiteral("eta0"), QStringLiteral("zero-shear viscosity")},
      {QStringLiteral("etaInf"), QStringLiteral("infinite-shear viscosity")},
      {QStringLiteral("lambda"), QStringLiteral("relaxation time")},
      {QStringLiteral("tau0"), QStringLiteral("yield stress")},
  };
  return kLabels.value(key, key);
}

QString modelLabel(const QString &model) {
  static const QHash<QString, QString> kLabels = {{QStringLiteral("powerLaw"), QStringLiteral("power law")},
                                                  {QStringLiteral("CrossPowerLaw"), QStringLiteral("Cross model")},
                                                  {QStringLiteral("BirdCarreau"), QStringLiteral("Bird-Carreau model")},
                                                  {QStringLiteral("HerschelBulkley"), QStringLiteral("Herschel-Bulkley model")}};
  return kLabels.value(model, model);
}

} // namespace

QStringList RheologyModule::properties(const QString &model) {
  if (model == QLatin1String("powerLaw"))
    return {QStringLiteral("K"), QStringLiteral("n"), QStringLiteral("etaMin"), QStringLiteral("etaMax")};
  if (model == QLatin1String("CrossPowerLaw") || model == QLatin1String("BirdCarreau"))
    return {QStringLiteral("eta0"), QStringLiteral("etaInf"), QStringLiteral("lambda"), QStringLiteral("n")};
  if (model == QLatin1String("HerschelBulkley"))
    return {QStringLiteral("tau0"), QStringLiteral("K"), QStringLiteral("n"), QStringLiteral("eta0")};
  return {QStringLiteral("nu")};
}

QList<Issue> RheologyModule::check(const QString &model, const QJsonObject &material, const QString &owner, const QString &path) {
  QList<Issue> issues;
  const QString what = newtonian(model) ? QStringLiteral("a Newtonian fluid") : QStringLiteral("the ") + modelLabel(model);
  const auto value = [&](const QString &key) { return material.value(key).toDouble(); };
  bool complete = true;
  for (const QString &key : properties(model)) {
    if (!material.value(key).isDouble()) {
      issues << Issue::error(QStringLiteral("%1 has no %2, which %3 needs.").arg(owner, label(key), what), path);
      complete = false;
    }
  }
  if (!material.value(QStringLiteral("rho")).isDouble() || value(QStringLiteral("rho")) <= 0) {
    issues << Issue::error(QStringLiteral("%1's density must be above 0.").arg(owner), path);
    complete = false;
  }
  if (!complete || newtonian(model))
    return issues;
  const auto positive = [&](const QString &key) {
    if (value(key) <= 0)
      issues << Issue::error(QStringLiteral("%1's %2 must be above 0 for %3.").arg(owner, label(key), what), path);
  };
  positive(QStringLiteral("n"));
  if (model == QLatin1String("powerLaw")) {
    positive(QStringLiteral("K"));
    if (value(QStringLiteral("etaMax")) <= value(QStringLiteral("etaMin")))
      issues << Issue::error(QStringLiteral("%1's highest viscosity must be above its lowest for the power law.").arg(owner), path);
  } else if (model == QLatin1String("HerschelBulkley")) {
    positive(QStringLiteral("K"));
    positive(QStringLiteral("eta0"));
  } else {
    positive(QStringLiteral("eta0"));
    positive(QStringLiteral("lambda"));
    if (value(QStringLiteral("etaInf")) >= value(QStringLiteral("eta0")))
      issues << Issue::error(QStringLiteral("%1's infinite-shear viscosity must be below its zero-shear viscosity for %2.").arg(owner, what), path);
  }
  if (model == QLatin1String("CrossPowerLaw") && value(QStringLiteral("n")) >= 1)
    issues << Issue::error(QStringLiteral("%1's power-law index must be below 1 for the Cross model, which thins with shear.").arg(owner), path);
  return issues;
}

QList<QPair<QString, double>> RheologyModule::coefficients(const QString &model, const QJsonObject &material, bool withNu0) {
  const double rho = material.value(QStringLiteral("rho")).toDouble();
  const auto kinematic = [&](const char *key) { return material.value(QLatin1String(key)).toDouble() / rho; };
  const auto value = [&](const char *key) { return material.value(QLatin1String(key)).toDouble(); };
  QList<QPair<QString, double>> coefficients;
  if (model == QLatin1String("powerLaw")) {
    coefficients = {{QStringLiteral("k"), kinematic("K")},
                    {QStringLiteral("n"), value("n")},
                    {QStringLiteral("nuMin"), kinematic("etaMin")},
                    {QStringLiteral("nuMax"), kinematic("etaMax")}};
  } else if (model == QLatin1String("CrossPowerLaw")) {
    // nu = nuInf + (nu0 - nuInf) / (1 + (m sr)^n): at high shear rates nu ~ sr^-n, so
    // OpenFOAM's n is 1 minus the power-law index (v2606 CrossPowerLaw.C, 12's)
    if (withNu0)
      coefficients << qMakePair(QStringLiteral("nu0"), kinematic("eta0"));
    coefficients << qMakePair(QStringLiteral("nuInf"), kinematic("etaInf")) << qMakePair(QStringLiteral("m"), value("lambda"))
                 << qMakePair(QStringLiteral("n"), 1 - value("n"));
  } else if (model == QLatin1String("BirdCarreau")) {
    // nu = nuInf + (nu0 - nuInf) (1 + (k sr)^a)^((n - 1)/a), a = 2 (both forks' default)
    if (withNu0)
      coefficients << qMakePair(QStringLiteral("nu0"), kinematic("eta0"));
    coefficients << qMakePair(QStringLiteral("nuInf"), kinematic("etaInf")) << qMakePair(QStringLiteral("k"), value("lambda"))
                 << qMakePair(QStringLiteral("n"), value("n"));
  } else if (model == QLatin1String("HerschelBulkley")) {
    // nu = min(nu0, (tau0 + k sr^n) / sr)
    coefficients = {{QStringLiteral("k"), kinematic("K")}, {QStringLiteral("n"), value("n")}, {QStringLiteral("tau0"), kinematic("tau0")}};
    if (withNu0)
      coefficients << qMakePair(QStringLiteral("nu0"), kinematic("eta0"));
  }
  return coefficients;
}

double RheologyModule::newtonianNu(const QString &model, const QJsonObject &material) {
  if (properties(model).contains(QStringLiteral("eta0")))
    return material.value(QStringLiteral("eta0")).toDouble() / material.value(QStringLiteral("rho")).toDouble();
  if (material.value(QStringLiteral("nu")).isDouble())
    return material.value(QStringLiteral("nu")).toDouble();
  // A power law's highest viscosity, which it has where the fluid hardly shears
  return material.value(QStringLiteral("etaMax")).toDouble() / material.value(QStringLiteral("rho")).toDouble();
}

void RheologyModule::writeEsiModel(DictNode &node, const QString &model, const QJsonObject &material) {
  node.set(QStringLiteral("transportModel"), newtonian(model) ? QStringLiteral("Newtonian") : model);
  if (newtonian(model))
    return;
  DictNode &coeffs = node.sub(model + QStringLiteral("Coeffs"));
  for (const auto &[key, value] : coefficients(model, material, true))
    coeffs.set(key, value);
}

QList<Issue> RheologyModule::contribute(const ModuleContext &context) const {
  const EffectiveRegion &region = context.region;
  const IForkAdapter &adapter = context.adapter;
  const QString model = region.option(id(), QStringLiteral("model")).toString();
  // Only where the flow module put a single fluid's nu: a compressible solver's viscosity
  // is in its thermophysical properties, and VoF writes each phase's model itself
  // (Foundation's physicalProperties is also a buoyant fluid's thermophysical properties,
  // whose viscosity is its transport's mu)
  const QString path = context.layout.pathFor(adapter.name(ForkName::TransportDict), region.name);
  if (region.materialName.isEmpty() || !region.hasModule(QStringLiteral("incompressibleFlow")) || !context.builder.contains(path)) {
    if (!newtonian(model))
      return {Issue::notImplemented(QStringLiteral("non-Newtonian viscosity (%1) of a compressible fluid").arg(model))};
    return {};
  }
  const QString materialPath = ScopePath::region(region.name) + QStringLiteral("/material");
  QList<Issue> issues = check(model, region.material, region.materialName, materialPath);
  if (hasErrors(issues))
    return issues;
  DictNode &transport = context.builder.file(path).root;
  // Foundation's models are laminar momentum transport; ESI's a transport model
  if (!adapter.supports(QStringLiteral("rheology:laminarModel"))) {
    writeEsiModel(transport, model, region.material);
    if (!newtonian(model))
      transport.set(QStringLiteral("nu"), newtonianNu(model, region.material));
    return issues;
  }
  // Foundation: the constant viscosity is the model's nu0; the model is a laminar one
  transport.set(adapter.name(ForkName::ViscosityModelKey), adapter.name(ForkName::NewtonianViscosity));
  if (newtonian(model))
    return issues;
  if (region.facets.value(QStringLiteral("turbulence"), QStringLiteral("laminar")) != QLatin1String("laminar")) {
    issues << Issue::error(QStringLiteral("On this OpenFOAM a non-Newtonian viscosity is a laminar model: choose laminar flow, or a Newtonian fluid."),
                           ScopePath::moduleOption(region.name, id(), QStringLiteral("model")));
    return issues;
  }
  transport.set(QStringLiteral("nu"), newtonianNu(model, region.material));
  DictNode &laminar = context.file(adapter.name(ForkName::MomentumTransportDict)).root.sub(QStringLiteral("laminar"));
  laminar.set(QStringLiteral("model"), adapter.name(ForkName::GeneralisedNewtonianModel)).set(QStringLiteral("viscosityModel"), model);
  DictNode &coeffs = laminar.sub(model + QStringLiteral("Coeffs"));
  for (const auto &[key, value] : coefficients(model, region.material, false))
    coeffs.set(key, value);
  return issues;
}
