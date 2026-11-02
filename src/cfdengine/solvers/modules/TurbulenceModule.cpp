#include "TurbulenceModule.h"

#include "../ForkAdapter.h"
#include "FieldFile.h"

namespace {

const FieldSpec kK{QStringLiteral("k"), QStringLiteral("volScalarField"), QStringLiteral("[0 2 -2 0 0 0 0]")};
const FieldSpec kEpsilon{QStringLiteral("epsilon"), QStringLiteral("volScalarField"), QStringLiteral("[0 2 -3 0 0 0 0]")};
const FieldSpec kOmega{QStringLiteral("omega"), QStringLiteral("volScalarField"), QStringLiteral("[0 0 -1 0 0 0 0]")};
const FieldSpec kNuTilda{QStringLiteral("nuTilda"), QStringLiteral("volScalarField"), QStringLiteral("[0 2 -1 0 0 0 0]")};
const FieldSpec kNut{QStringLiteral("nut"), QStringLiteral("volScalarField"), QStringLiteral("[0 2 -1 0 0 0 0]")};

// Defaults close to pitzDaily's, for a flow of about 10 m/s
double inletValue(const Region &region, const QString &field) {
  static const QMap<QString, double> kDefaults = {{QStringLiteral("k"), 0.375},
                                                  {QStringLiteral("epsilon"), 14.855},
                                                  {QStringLiteral("omega"), 440.15},
                                                  {QStringLiteral("nuTilda"), 4.5e-05}};
  return region.value(QStringLiteral("turbulence.") + field, kDefaults.value(field)).toDouble();
}

// What a wall gives each field, in pitzDaily (kEpsilon) and airFoil2D (SpalartAllmaras)
QString wallFunction(const QString &field, const QString &model) {
  if (field == QLatin1String("k"))
    return QStringLiteral("kqRWallFunction");
  if (field == QLatin1String("epsilon"))
    return QStringLiteral("epsilonWallFunction");
  if (field == QLatin1String("omega"))
    return QStringLiteral("omegaWallFunction");
  if (field == QLatin1String("nut"))
    return model == QLatin1String("kEpsilon") || model == QLatin1String("kOmegaSST")
               ? QStringLiteral("nutkWallFunction")
               : QStringLiteral("nutUSpaldingWallFunction");
  return {};
}

} // namespace

QStringList TurbulenceModule::models() {
  return {QStringLiteral("laminar"), QStringLiteral("kEpsilon"), QStringLiteral("kOmegaSST"),
          QStringLiteral("SpalartAllmaras"), QStringLiteral("Smagorinsky")};
}

QString TurbulenceModule::model(const Region &region) {
  return region.value(QStringLiteral("turbulence.model"), QStringLiteral("kOmegaSST")).toString();
}

QString TurbulenceModule::modelClass(const QString &model) {
  if (model == QLatin1String("laminar"))
    return QStringLiteral("laminar");
  if (model == QLatin1String("Smagorinsky"))
    return QStringLiteral("les");
  return QStringLiteral("rans");
}

QVector<FieldSpec> TurbulenceModule::fields(const Region &region) const {
  const QString chosen = model(region);
  if (chosen == QLatin1String("kEpsilon"))
    return {kK, kEpsilon, kNut};
  if (chosen == QLatin1String("kOmegaSST"))
    return {kK, kOmega, kNut};
  if (chosen == QLatin1String("SpalartAllmaras"))
    return {kNuTilda, kNut};
  if (chosen == QLatin1String("Smagorinsky"))
    return {kNut};
  return {};
}

QStringList TurbulenceModule::uiSections() const { return {QStringLiteral("turbulence")}; }

QStringList TurbulenceModule::bcTypes(const QString &field) const {
  const QStringList common = {QStringLiteral("fixedValue"), QStringLiteral("zeroGradient"), QStringLiteral("inletOutlet"),
                              QStringLiteral("symmetry"), QStringLiteral("empty")};
  if (field == QLatin1String("k"))
    return common + QStringList{QStringLiteral("kqRWallFunction"), QStringLiteral("turbulentIntensityKineticEnergyInlet")};
  if (field == QLatin1String("epsilon"))
    return common + QStringList{QStringLiteral("epsilonWallFunction"), QStringLiteral("turbulentMixingLengthDissipationRateInlet")};
  if (field == QLatin1String("omega"))
    return common + QStringList{QStringLiteral("omegaWallFunction"), QStringLiteral("turbulentMixingLengthFrequencyInlet")};
  if (field == QLatin1String("nuTilda"))
    return common;
  if (field == QLatin1String("nut"))
    return {QStringLiteral("calculated"), QStringLiteral("nutkWallFunction"), QStringLiteral("nutUSpaldingWallFunction"),
            QStringLiteral("nutLowReWallFunction"), QStringLiteral("symmetry"), QStringLiteral("empty")};
  return {};
}

QMap<QString, QString> TurbulenceModule::facetTags(const Region &region) const {
  return {{QStringLiteral("turbulence"), modelClass(model(region))}};
}

QList<Issue> TurbulenceModule::validate(const CaseModel &model) const {
  QList<Issue> issues;
  for (const Region &region : model.regions) {
    if (region.type == QLatin1String("fluid") && !models().contains(TurbulenceModule::model(region)))
      issues << Issue::error(QStringLiteral("Unknown turbulence model: %1").arg(TurbulenceModule::model(region)),
                             QStringLiteral("turbulence.model"));
  }
  return issues;
}

QList<Issue> TurbulenceModule::contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                                          const IForkAdapter &adapter) const {
  const QString chosen = TurbulenceModule::model(region);
  const QString kind = modelClass(chosen);
  DictNode &properties = builder.file(regionFile(model, region, adapter.name(ForkName::MomentumTransportDict)),
                                      QStringLiteral("dictionary"), QStringLiteral("constant"))
                             .root;
  if (kind == QLatin1String("laminar")) {
    properties.set(QStringLiteral("simulationType"), QStringLiteral("laminar"));
  } else if (kind == QLatin1String("rans")) {
    properties.set(QStringLiteral("simulationType"), QStringLiteral("RAS"));
    properties.sub(QStringLiteral("RAS"))
        .set(adapter.name(ForkName::RasModelKey), chosen)
        .set(QStringLiteral("turbulence"), QStringLiteral("on"))
        .set(QStringLiteral("printCoeffs"), QStringLiteral("on"));
  } else {
    properties.set(QStringLiteral("simulationType"), QStringLiteral("LES"));
    DictNode &les = properties.sub(QStringLiteral("LES"));
    les.set(adapter.name(ForkName::LesModelKey), chosen)
        .set(QStringLiteral("turbulence"), QStringLiteral("on"))
        .set(QStringLiteral("printCoeffs"), QStringLiteral("on"))
        .set(QStringLiteral("delta"), QStringLiteral("cubeRootVol"));
    les.sub(QStringLiteral("cubeRootVolCoeffs")).set(QStringLiteral("deltaCoeff"), 1);
  }

  const bool steady = isSteadyCase(builder, model, region);
  DictNode &schemes = builder.file(regionFile(model, region, QStringLiteral("system/fvSchemes"))).root;
  QStringList solved;
  for (const FieldSpec &field : fields(region)) {
    if (field.name == QLatin1String("nut")) {
      writeField(builder, model, region, field, QStringLiteral("0"), [&](DictNode &bc, const BoundaryPatch &patch) {
        bc.set(QStringLiteral("type"), adapter.bcName(patch.type == QLatin1String("wall") ? wallFunction(field.name, chosen)
                                                                                          : QStringLiteral("calculated")));
        bc.set(QStringLiteral("value"), QStringLiteral("uniform 0"));
      });
      continue;
    }
    const QString value = foamNumber(inletValue(region, field.name));
    writeField(builder, model, region, field, value, [&](DictNode &bc, const BoundaryPatch &patch) {
      if (patch.type == QLatin1String("inlet")) {
        bc.set(QStringLiteral("type"), adapter.bcName(QStringLiteral("fixedValue")));
        bc.set(QStringLiteral("value"), QStringLiteral("uniform ") + value);
      } else if (patch.type == QLatin1String("wall")) {
        // Spalart–Allmaras' nuTilda is zero at a wall
        if (field.name == QLatin1String("nuTilda")) {
          bc.set(QStringLiteral("type"), adapter.bcName(QStringLiteral("fixedValue")));
          bc.set(QStringLiteral("value"), QStringLiteral("uniform 0"));
        } else {
          bc.set(QStringLiteral("type"), adapter.bcName(wallFunction(field.name, chosen)));
          bc.set(QStringLiteral("value"), QStringLiteral("uniform ") + value);
        }
      } else {
        bc.set(QStringLiteral("type"), adapter.bcName(QStringLiteral("zeroGradient")));
      }
    });
    schemes.sub(QStringLiteral("divSchemes"))
        .set(QStringLiteral("div(phi,%1)").arg(field.name), convectionScheme(steady, QStringLiteral("Gauss limitedLinear 1")));
    solved << field.name;
  }
  if (kind == QLatin1String("rans"))
    schemes.sub(QStringLiteral("wallDist")).set(QStringLiteral("method"), QStringLiteral("meshWave"));
  if (!solved.isEmpty())
    linearSolver(builder, model, region, QStringLiteral("\"(%1)\"").arg(solved.join(QLatin1Char('|'))))
        .set(QStringLiteral("solver"), QStringLiteral("smoothSolver"))
        .set(QStringLiteral("smoother"), QStringLiteral("symGaussSeidel"))
        .set(QStringLiteral("tolerance"), 1e-05)
        .set(QStringLiteral("relTol"), 0.1);
  return {};
}
