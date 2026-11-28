#include "TurbulenceModule.h"

#include "../ForkAdapter.h"

QList<Issue> TurbulenceModule::contribute(const ModuleContext &context) const {
  const EffectiveRegion &region = context.region;
  const IForkAdapter &adapter = context.adapter;
  const QString model = region.option(id(), QStringLiteral("model")).toString();
  // The facet's tag of the model, from modules.json: laminar, rans, or les
  const QString kind = region.facets.value(QStringLiteral("turbulence"), QStringLiteral("laminar"));
  DictNode &properties = context.file(adapter.name(ForkName::MomentumTransportDict)).root;
  if (kind == QLatin1String("laminar")) {
    properties.set(QStringLiteral("simulationType"), QStringLiteral("laminar"));
  } else if (kind == QLatin1String("rans")) {
    properties.set(QStringLiteral("simulationType"), QStringLiteral("RAS"));
    properties.sub(QStringLiteral("RAS"))
        .set(adapter.name(ForkName::RasModelKey), model)
        .set(QStringLiteral("turbulence"), QStringLiteral("on"))
        .set(QStringLiteral("printCoeffs"), QStringLiteral("on"));
  } else {
    properties.set(QStringLiteral("simulationType"), QStringLiteral("LES"));
    DictNode &les = properties.sub(QStringLiteral("LES"));
    les.set(adapter.name(ForkName::LesModelKey), model)
        .set(QStringLiteral("turbulence"), QStringLiteral("on"))
        .set(QStringLiteral("printCoeffs"), QStringLiteral("on"));
    // The filter width: the cell's, or that damped near walls (vortexShed's vanDriest),
    // as both forks read it (v2606 pimpleFoam/LES/vortexShed, 12 LESdeltas/vanDriestDelta)
    const QString delta = region.option(id(), QStringLiteral("delta")).toString(QStringLiteral("cubeRootVol"));
    const double deltaCoeff = region.option(id(), QStringLiteral("deltaCoeff")).toDouble(1);
    les.set(QStringLiteral("delta"), delta);
    DictNode &cell = delta == QLatin1String("vanDriest")
        ? les.sub(QStringLiteral("vanDriestCoeffs")).set(QStringLiteral("delta"), QStringLiteral("cubeRootVol"))
        : les;
    cell.sub(QStringLiteral("cubeRootVolCoeffs")).set(QStringLiteral("deltaCoeff"), deltaCoeff);
  }

  // The transported turbulence fields the model gave the region (nut is computed)
  for (const QString &field : {QStringLiteral("k"), QStringLiteral("epsilon"), QStringLiteral("omega"), QStringLiteral("nuTilda")}) {
    if (!region.hasField(field))
      continue;
    context.schemes()
        .sub(QStringLiteral("divSchemes"))
        .set(QStringLiteral("div(phi,%1)").arg(field),
             context.steady ? context.convectionScheme(QStringLiteral("Gauss upwind")) : QStringLiteral("Gauss limitedLinear 1"));
    // One entry each, so each field's solver can be changed apart
    context.linearSolver(field)
        .set(QStringLiteral("solver"), QStringLiteral("PBiCGStab"))
        .set(QStringLiteral("preconditioner"), QStringLiteral("DILU"))
        .set(QStringLiteral("tolerance"), 1e-06)
        .set(QStringLiteral("relTol"), 0.1)
        .set(QStringLiteral("maxIter"), 100);
  }
  // The wall distance, which RANS models, Spalart-Allmaras's DES forms, and van Driest's
  // damping read
  if (kind == QLatin1String("rans") || region.hasField(QStringLiteral("nuTilda"))
      || region.option(id(), QStringLiteral("delta")).toString() == QLatin1String("vanDriest"))
    context.schemes().sub(QStringLiteral("wallDist")).set(QStringLiteral("method"), QStringLiteral("meshWave"));
  return {};
}
