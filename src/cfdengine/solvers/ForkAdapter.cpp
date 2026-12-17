#include "ForkAdapter.h"

#include "DictBuilder.h"

#include "SolverDefinition.h"

#include <QHash>

namespace {

// OpenCFD/ESI releases (vNNNN)
// The settings both forks' refinement reads alike
void writeRefinementLevels(DictNode &node, const QString &field, const QJsonObject &options) {
  node.set(QStringLiteral("refineInterval"), options.value(QStringLiteral("refineInterval")).toInt(1))
      .set(QStringLiteral("field"), field)
      .set(QStringLiteral("lowerRefineLevel"), options.value(QStringLiteral("lowerRefineLevel")).toDouble(0.001))
      .set(QStringLiteral("upperRefineLevel"), options.value(QStringLiteral("upperRefineLevel")).toDouble(0.999))
      .set(QStringLiteral("nBufferLayers"), options.value(QStringLiteral("nBufferLayers")).toInt(1))
      .set(QStringLiteral("maxRefinement"), options.value(QStringLiteral("maxRefinement")).toInt(2))
      .set(QStringLiteral("maxCells"), options.value(QStringLiteral("maxCells")).toInt(1000000));
}

class EsiAdapter : public IForkAdapter {
public:
  explicit EsiAdapter(const QVersionNumber &version) { m_version = version; }

  QString unsupportedReason() const override { return {}; }
  // multiphaseMixture::correctContactAngle looks each pair up on either fraction's
  // condition (v2606 multiphaseInterFoam/laminar/damBreak4phase: on alpha.air, every pair,
  // theta0 thetaA thetaR uTheta), so each fraction gets every pair; "(a b) theta" is theta
  // through a, 180 - theta through b (correctBoundaryContactAngle's matched)
  void writeContactAngles(DictNode &condition, const QString &, const QStringList &phases, double theta) const override {
    QStringList pairs;
    for (int i = 0; i < phases.size(); ++i) {
      for (int j = i + 1; j < phases.size(); ++j)
        pairs << QStringLiteral("(%1 %2) %3 0 0 0").arg(phases[i], phases[j]).arg(theta);
    }
    condition.set(QStringLiteral("thetaProperties"), QStringLiteral("(%1)").arg(pairs.join(QLatin1Char(' '))));
  }
  // v2606 multiphase/interFoam/laminar/damBreakWithObstacle: dynamicRefineFvMesh, its
  // settings at the top level, correctFluxes with none for each flux it need not re-interpolate
  void writeRefinement(DictNode &root, const QString &field, const QJsonObject &options, const QStringList &fluxes) const override {
    root.set(QStringLiteral("dynamicFvMesh"), QStringLiteral("dynamicRefineFvMesh"));
    writeRefinementLevels(root, field, options);
    root.set(QStringLiteral("unrefineLevel"), 10);
    QStringList pairs;
    for (const QString &flux : fluxes)
      pairs << QStringLiteral("(%1 none)").arg(flux);
    root.set(QStringLiteral("correctFluxes"), QStringLiteral("(%1)").arg(pairs.join(QLatin1Char(' '))));
    root.set(QStringLiteral("dumpLevel"), QStringLiteral("true"));
  }
  QStringList requiredPrograms() const override {
    return {QStringLiteral("blockMesh"), QStringLiteral("snappyHexMesh"), QStringLiteral("surfaceFeatureExtract"),
            QStringLiteral("surfaceCheck"), QStringLiteral("surfaceTransformPoints"), QStringLiteral("surfacePatch"),
            QStringLiteral("surfaceClean"), QStringLiteral("surfaceSubset"), QStringLiteral("decomposePar"), QStringLiteral("reconstructParMesh"),
            QStringLiteral("checkMesh"), QStringLiteral("simpleFoam")};
  }
  QString featureExtractProgram() const override { return QStringLiteral("surfaceFeatureExtract"); }
  QString featureExtractDict() const override { return QStringLiteral("system/surfaceFeatureExtractDict"); }

  QString forkKey() const override { return QStringLiteral("esi"); }

  QString name(ForkName name) const override {
    // Checked against v2606: tutorials/incompressible/simpleFoam/pitzDaily,
    // incompressible/pisoFoam/LES/pitzDaily, and heatTransfer/buoyantSimpleFoam/buoyantCavity
    switch (name) {
    case ForkName::TransportDict: return QStringLiteral("constant/transportProperties");          // pitzDaily
    case ForkName::MomentumTransportDict: return QStringLiteral("constant/turbulenceProperties"); // pitzDaily
    case ForkName::ThermophysicalPropertiesDict: return QStringLiteral("constant/thermophysicalProperties"); // buoyantCavity
    case ForkName::ThermophysicalTransportDict: return {}; // buoyantCavity has none: Prt is in turbulenceProperties
    // buoyantCavity; hConstThermo.C reads Hf only (get<scalar>("Hf"))
    case ForkName::HeatOfFormationKey: return QStringLiteral("Hf");
    case ForkName::ViscosityModelKey: return QStringLiteral("transportModel");                   // pitzDaily
    case ForkName::NewtonianViscosity: return QStringLiteral("Newtonian");                        // pitzDaily
    case ForkName::RasModelKey: return QStringLiteral("RASModel");                               // pitzDaily
    case ForkName::LesModelKey: return QStringLiteral("LESModel");                               // pisoFoam/LES/pitzDaily
    // src/TurbulenceModels/turbulenceModels/laminar/generalizedNewtonian, v2306 to v2606
    case ForkName::GeneralisedNewtonianModel: return QStringLiteral("generalizedNewtonian");
    // multiphase/interFoam/laminar/damBreak/damBreak: phases, each phase's transport, and sigma
    case ForkName::VoFPhasesDict: return QStringLiteral("constant/transportProperties");
    case ForkName::PhasePropertiesDict: return {};
    // incompressible/simpleFoam/mixerVessel2D
    case ForkName::MRFPropertiesDict: return QStringLiteral("constant/MRFProperties");
    // TODO(verify): incompressible/porousSimpleFoam uses porosityProperties; fvOptions
    // takes explicitPorositySource
    case ForkName::FvModelsDict: return QStringLiteral("constant/fvOptions");
    // heatTransfer/chtMultiRegionSimpleFoam/multiRegionHeaterRadiation
    case ForkName::RegionPropertiesDict: return QStringLiteral("constant/regionProperties");
    // src/meshTools/topoSet/cellSources/sphereToCell: origin, with centre accepted before 1806
    case ForkName::SphereCentreKey: return QStringLiteral("origin");
    }
    return {};
  }

  QList<QPair<QString, QString>> keywordEntries(const QString &symbol, const QString &value) const override {
    // src/functionObjects/solvers/scalarTransport: a constant D when present
    if (symbol == QLatin1String("scalarTransport.D"))
      return {{QStringLiteral("D"), value}};
    // A function object's library by name (pimpleFoam/RAS/TJunction: libs (solverFunctionObjects))
    if (symbol == QLatin1String("libs"))
      return {{QStringLiteral("libs"), QStringLiteral("(%1)").arg(value)}};
    // Each equation's residuals (etc/caseDicts/postProcessing/numerical/solverInfo.cfg),
    // in postProcessing/<name>/<start>/solverInfo.dat
    if (symbol == QLatin1String("residuals.type"))
      return {{QStringLiteral("type"), QStringLiteral("solverInfo")}};
    // A wall turning with an MRF zone: ESI turns every wall face in the zone itself, unless
    // listed in nonRotatingPatches (multiphaseInterFoam/laminar/mixerVessel2D's rotor: noSlip)
    if (symbol == QLatin1String("rotatingWall"))
      return {{QStringLiteral("type"), QStringLiteral("noSlip")}};
    // interFoam's contact angle at a wall (multiphase/interFoam/laminar/capillaryRise's walls)
    if (symbol == QLatin1String("contactAngle"))
      return {{QStringLiteral("type"), QStringLiteral("constantAlphaContactAngle")}};
    // multiRegionHeaterRadiation's changeDictionaryDicts: kappaMethod fluidThermo or solidThermo
    if (symbol == QLatin1String("coupledTemperature"))
      return {{QStringLiteral("type"), QStringLiteral("compressible::turbulentTemperatureCoupledBaffleMixed")},
              {QStringLiteral("Tnbr"), QStringLiteral("T")},
              {QStringLiteral("kappaMethod"), value}};
    // A wall's heat flux, power, or convection to the outside (src/thermoTools/
    // derivedFvPatchFields/externalWallHeatFluxTemperature: mode flux, power, or
    // coefficient, and κ from the region's thermo as the coupled temperature takes it)
    if (symbol.startsWith(QLatin1String("externalWallHeat.")))
      return {{QStringLiteral("type"), QStringLiteral("externalWallHeatFluxTemperature")},
              {QStringLiteral("mode"), symbol.mid(17)},
              {QStringLiteral("kappaMethod"), value}};
    // A cutting plane of a surfaces function object
    // (etc/caseDicts/postProcessing/visualization/surfaces.cfg: cuttingPlane, pointAndNormalDict)
    if (symbol == QLatin1String("cutPlane.point"))
      return {{QStringLiteral("type"), QStringLiteral("cuttingPlane")},
              {QStringLiteral("planeType"), QStringLiteral("pointAndNormal")},
              {QStringLiteral("pointAndNormalDict/basePoint"), value}};
    if (symbol == QLatin1String("cutPlane.normal"))
      return {{QStringLiteral("pointAndNormalDict/normalVector"), value}};
    // Static pressure in Pa from kinematic p: mode static, scaled by rhoInf, plus pRef
    // (src/functionObjects/field/pressure/pressure.C: mode, rho, rhoInf, pRef default 0)
    if (symbol == QLatin1String("pressure.static"))
      return {{QStringLiteral("mode"), QStringLiteral("static")}, {QStringLiteral("rho"), QStringLiteral("rhoInf")},
              {QStringLiteral("rhoInf"), value}};
    if (symbol == QLatin1String("pressure.pRef"))
      return {{QStringLiteral("pRef"), value}};
    // Monitors, each run on v2606 with pitzDaily (MonitorsInstallTest). patchProbes reads a
    // list of patches (src/sampling/probes/patchProbes.C)
    if (symbol == QLatin1String("patchProbes.patch"))
      return {{QStringLiteral("patches"), QStringLiteral("(%1)").arg(value)}};
    // volFieldValue over every cell (etc/caseDicts/postProcessing/minMax/cellMinMax.cfg)
    if (symbol == QLatin1String("volFieldValue.all"))
      return {{QStringLiteral("regionType"), QStringLiteral("all")}};
    // A field's minimum or maximum: fieldMinMax does both here, so these are unused
    if (symbol == QLatin1String("volFieldValue.min") || symbol == QLatin1String("volFieldValue.max"))
      return {{QStringLiteral("operation"), symbol.section(QLatin1Char('.'), -1)}};
    return IForkAdapter::keywordEntries(symbol, value);
  }

  QString algorithmDict(const QString &algorithm) const override {
    // icoFoam and pisoFoam read PISO (v2606: incompressible/icoFoam/cavity/cavity,
    // incompressible/pisoFoam/RAS/cavity); pimpleFoam reads PIMPLE
    if (algorithm == QLatin1String("simple"))
      return QStringLiteral("SIMPLE");
    return algorithm == QLatin1String("piso") ? QStringLiteral("PISO") : QStringLiteral("PIMPLE");
  }

  bool supports(const QString &feature) const override {
    // Compressible generalizedNewtonian: makeLaminarModel(generalizedNewtonian) in
    // src/TurbulenceModels/compressible/turbulentFluidThermoModels/turbulentFluidThermoModels.C,
    // checked in v2306, v2406, v2512, and v2606
    static const QHash<QString, QVersionNumber> kSince = {
        {QStringLiteral("buoyantSimpleFoam:rheology:non-newtonian"), QVersionNumber(2306)},
        {QStringLiteral("buoyantPimpleFoam:rheology:non-newtonian"), QVersionNumber(2306)},
        {QStringLiteral("rhoSimpleFoam:rheology:non-newtonian"), QVersionNumber(2306)},
        {QStringLiteral("rhoPimpleFoam:rheology:non-newtonian"), QVersionNumber(2306)},
        // A VoF phase's own viscosity model: viscosityModel::New of each phase's
        // dictionary (incompressibleTwoPhaseMixture; multiphaseInterFoam's
        // multiphaseMixture/phase.C), v2306 to v2606
        {QStringLiteral("interFoam:rheology:non-newtonian"), QVersionNumber(2306)},
        {QStringLiteral("multiphaseInterFoam:rheology:non-newtonian"), QVersionNumber(2306)},
    };
    // damBreak's fvSolution: cAlpha in "alpha.water.*", and div(phirb,alpha) for the
    // compression flux
    if (feature == QLatin1String("vof:cAlpha"))
      return true;
    // #eval works out an expression in a dictionary without compiling anything
    // (functionEntries/evalEntry, v1912 on; checked with foamDictionary -expand in v2606),
    // where #calc compiles C++, which an installation without a compiler cannot
    if (feature == QLatin1String("dictionary:eval"))
      return true;
    // A parallel run whose mesh changes (refinement) leaves each time's mesh per processor
    // without the addressing reconstructPar needs: reconstructParMesh first, as v2606's
    // multiphase/interFoam/laminar/oscillatingBox does (12's reconstructPar does both)
    if (feature == QLatin1String("reconstruct:changingMesh"))
      return true;
    // Every wall face in an MRF zone turns with it (MRFZone, nonRotatingPatches), where the
    // Foundation's needs the walls given MRFnoSlip
    if (feature == QLatin1String("MRF:rotatingWallsByZone"))
      return true;
    // Monitors Foundation has no function object for: present in the sources of v2306
    // to v2606, and run on v2606 (MonitorsInstallTest) but for heatTransferCoeff, as no
    // solver STORM writes solves energy yet. surfaceFieldValue's uniformity and
    // weightedUniformity (src/functionObjects/field/fieldValues/surfaceFieldValue),
    // continuityError, valueAverage, and heatTransferCoeff (src/functionObjects/field)
    static const QStringList kMonitors = {QStringLiteral("monitor:uniformity"), QStringLiteral("monitor:continuityError"),
                                          QStringLiteral("monitor:valueAverage"), QStringLiteral("monitor:heatTransferCoeff")};
    if (kMonitors.contains(feature))
      return m_version.isNull() || m_version >= QVersionNumber(2306);
    const auto it = kSince.constFind(feature);
    return it != kSince.cend() && (m_version.isNull() || m_version >= *it);
  }

  // decomposePar.C: -no-fields in v2306 to v2606
  QString decomposeMeshOnly() const override { return QStringLiteral("-no-fields"); }

  QString renumberMeshNoFields() const override {
    // renumberMesh.C: -no-fields from v2406 (v2406, v2512, v2606); v2306 has none
    return m_version.isNull() || m_version >= QVersionNumber(2406) ? QStringLiteral("-no-fields") : QString();
  }

  QString meshConverter(const QString &format) const override {
    // applications/utilities/mesh/conversion of v2306 to v2606, each but ccmToFoam run on
    // v2606 (MeshImportInstallTest). ccmToFoam is built only with ThirdParty's libccmio.
    // No sammToFoam or star3ToFoam, whose files star4ToFoam does not read (12: "Bad token"
    // at the first line of nacaAirfoil.vrt).
    static const QHash<QString, QString> kConverters = {
        {QStringLiteral("blockMesh"), QStringLiteral("blockMesh")},
        {QStringLiteral("ansys"), QStringLiteral("ansysToFoam")},
        {QStringLiteral("ccm"), QStringLiteral("ccmToFoam")},
        {QStringLiteral("cfx4"), QStringLiteral("cfx4ToFoam")},
        {QStringLiteral("ensight"), QStringLiteral("ensightToFoam")},
        {QStringLiteral("fire"), QStringLiteral("fireToFoam")},
        {QStringLiteral("fluent3D"), QStringLiteral("fluent3DMeshToFoam")},
        {QStringLiteral("fluent"), QStringLiteral("fluentMeshToFoam")},
        {QStringLiteral("gambit"), QStringLiteral("gambitToFoam")},
        {QStringLiteral("gmsh"), QStringLiteral("gmshToFoam")},
        {QStringLiteral("ideasUnv"), QStringLiteral("ideasUnvToFoam")},
        {QStringLiteral("kiva"), QStringLiteral("kivaToFoam")},
        {QStringLiteral("adventure"), QStringLiteral("mshToFoam")},
        {QStringLiteral("netgen"), QStringLiteral("netgenNeutralToFoam")},
        {QStringLiteral("plot3d"), QStringLiteral("plot3dToFoam")},
        {QStringLiteral("star4"), QStringLiteral("star4ToFoam")},
        {QStringLiteral("tetgen"), QStringLiteral("tetgenToFoam")},
    };
    return kConverters.value(format);
  }
};

// Foundation releases from 11 on, where foamRun with a solver module replaces the
// application solvers. Releases up to 10 have the classic names and are not handled.
class FoundationAdapter : public IForkAdapter {
public:
  explicit FoundationAdapter(const QVersionNumber &version) { m_version = version; }

  // Meshing still uses ESI's utilities, such as surfaceFeatureExtract, so the
  // workflow cannot run here yet; names below serve case generation
  // 12 incompressibleVoF/damBreak3D: a topoChanger of type refiner, from libfvMeshTopoChangers;
  // it re-interpolates fluxes itself
  void writeRefinement(DictNode &root, const QString &field, const QJsonObject &options, const QStringList &) const override {
    DictNode &changer = root.sub(QStringLiteral("topoChanger"));
    changer.set(QStringLiteral("type"), QStringLiteral("refiner"))
        .set(QStringLiteral("libs"), QStringLiteral("(\"libfvMeshTopoChangers.so\")"))
        .set(QStringLiteral("mover"), QStringLiteral("none"));
    writeRefinementLevels(changer, field, options);
    changer.set(QStringLiteral("dumpLevel"), QStringLiteral("true"));
  }
  // Each fraction's angle against every other phase, through itself (12
  // incompressibleMultiphaseVoF/damBreak4phaseLaminar: contactAngleProperties { air { theta0
  // 90; } ... }); correctContactAngle requires a pair's two to be each other's reverse, 180
  // less, so theta, through the phase listed first, is 180 - theta from the later one
  void writeContactAngles(DictNode &condition, const QString &phase, const QStringList &phases, double theta) const override {
    DictNode &angles = condition.sub(QStringLiteral("contactAngleProperties"));
    const qsizetype own = phases.indexOf(phase);
    for (qsizetype i = 0; i < phases.size(); ++i) {
      if (i != own)
        angles.sub(phases[i]).set(QStringLiteral("theta0"), own < i ? theta : 180 - theta);
    }
  }
  QString unsupportedReason() const override {
    return QStringLiteral("STORM does not support OpenFOAM Foundation releases yet. "
                          "Choose an OpenCFD/ESI release (vNNNN).");
  }
  QStringList requiredPrograms() const override { return {}; }
  QString featureExtractProgram() const override { return {}; }
  QString featureExtractDict() const override { return {}; }

  QString forkKey() const override { return QStringLiteral("foundation"); }

  QString name(ForkName name) const override {
    // Checked against 12: tutorials/incompressibleFluid/pitzDailySteady and
    // pitzDailyLES, and fluid/buoyantCavity and fluid/cavity. TODO(verify) for 11 and 13.
    switch (name) {
    case ForkName::TransportDict: return QStringLiteral("constant/physicalProperties");            // pitzDailySteady
    case ForkName::MomentumTransportDict: return QStringLiteral("constant/momentumTransport");     // pitzDailySteady
    case ForkName::ThermophysicalPropertiesDict: return QStringLiteral("constant/physicalProperties"); // buoyantCavity
    case ForkName::ThermophysicalTransportDict: return QStringLiteral("constant/thermophysicalTransport"); // fluid/cavity
    // buoyantCavity; hConstThermo.C reads hf, and Hf for backward compatibility
    case ForkName::HeatOfFormationKey: return QStringLiteral("hf");
    case ForkName::ViscosityModelKey: return QStringLiteral("viscosityModel");                     // pitzDailySteady
    case ForkName::NewtonianViscosity: return QStringLiteral("constant");                          // pitzDailySteady
    case ForkName::RasModelKey: return QStringLiteral("model");                                    // pitzDailySteady
    case ForkName::LesModelKey: return QStringLiteral("model");                                    // pitzDailyLES
    // src/MomentumTransportModels/momentumTransportModels/laminar/generalisedNewtonian, 12
    case ForkName::GeneralisedNewtonianModel: return QStringLiteral("generalisedNewtonian");
    // incompressibleVoF/damBreakLaminar: phases and sigma in phaseProperties, each phase in
    // physicalProperties.<phase>
    case ForkName::VoFPhasesDict: return QStringLiteral("constant/phaseProperties");
    case ForkName::PhasePropertiesDict: return QStringLiteral("constant/physicalProperties");
    // TODO(verify): incompressibleFluid/mixerVessel2DMRF
    case ForkName::MRFPropertiesDict: return QStringLiteral("constant/MRFProperties");
    // damBreakLaminar has constant/fvModels
    case ForkName::FvModelsDict: return QStringLiteral("constant/fvModels");
    // multiRegion/CHT/heatedDuct: regionSolvers in controlDict, no regionProperties
    case ForkName::RegionPropertiesDict: return {};
    // src/meshTools/sets/cellSources/sphereToCell
    case ForkName::SphereCentreKey: return QStringLiteral("centre");
    }
    return {};
  }

  QList<QPair<QString, QString>> keywordEntries(const QString &symbol, const QString &value) const override {
    // src/functionObjects/solvers/scalarTransport reads diffusivity, and D when constant
    if (symbol == QLatin1String("scalarTransport.D"))
      return {{QStringLiteral("diffusivity"), QStringLiteral("constant")}, {QStringLiteral("D"), value}};
    // A function object's library as a quoted file name, which 12 requires
    // (etc/caseDicts/functions/solvers/scalarTransport.cfg: libs ("libsolverFunctionObjects.so"))
    if (symbol == QLatin1String("libs"))
      return {{QStringLiteral("libs"), QStringLiteral("(\"lib%1.so\")").arg(value)}};
    // etc/caseDicts/functions/numerical/residuals.cfg, in postProcessing/<name>/<start>/residuals.dat
    if (symbol == QLatin1String("residuals.type"))
      return {{QStringLiteral("type"), QStringLiteral("residuals")}};
    // incompressibleMultiphaseVoF/mixerVessel2DMRF's rotor: MRFnoSlip, without which the
    // MRF zone stops (MRFZone::checkMRFBCs)
    if (symbol == QLatin1String("rotatingWall"))
      return {{QStringLiteral("type"), QStringLiteral("MRFnoSlip")}};
    // 12 has no constantAlphaContactAngle: incompressibleVoF/capillaryRise's walls are
    // contactAngle, with the same theta0 and limit
    if (symbol == QLatin1String("contactAngle"))
      return {{QStringLiteral("type"), QStringLiteral("contactAngle")}};
    // multiRegion/CHT/heatedDuct's 0/*/T: the thermal conductivity comes from each region
    if (symbol == QLatin1String("coupledTemperature"))
      return {{QStringLiteral("type"), QStringLiteral("coupledTemperature")}};
    // externalTemperature (src/ThermophysicalTransportModels/coupledThermophysicalTransportModels/
    // derivedFvPatchFields/externalTemperature): q, Q, or h with Ta say which, and κ comes
    // from the region's thermophysical transport model
    if (symbol.startsWith(QLatin1String("externalWallHeat.")))
      return {{QStringLiteral("type"), QStringLiteral("externalTemperature")}};
    // etc/caseDicts/functions/surface/cutPlaneSurface.cfg: cutPlane with point and normal
    if (symbol == QLatin1String("cutPlane.point"))
      return {{QStringLiteral("type"), QStringLiteral("cutPlane")},
              {QStringLiteral("planeType"), QStringLiteral("pointAndNormal")},
              {QStringLiteral("point"), value}};
    if (symbol == QLatin1String("cutPlane.normal"))
      return {{QStringLiteral("normal"), value}};
    // etc/caseDicts/functions/pressure/staticPressureIncompressible.cfg; calcTotal and
    // calcCoeff are required (src/functionObjects/field/pressure/pressure.C)
    if (symbol == QLatin1String("pressure.static"))
      return {{QStringLiteral("calcTotal"), QStringLiteral("no")}, {QStringLiteral("calcCoeff"), QStringLiteral("no")},
              {QStringLiteral("rho"), QStringLiteral("rhoInf")}, {QStringLiteral("rhoInf"), value}};
    // 12 reads pRef only with calcTotal: static pressure has no offset there
    if (symbol == QLatin1String("pressure.pRef"))
      return {};
    // Monitors, each run on 12 with pitzDailySteady (MonitorsInstallTest). patchProbes
    // reads one patch, patchName (src/sampling/probes/patchProbes.C, 12 and 13)
    if (symbol == QLatin1String("patchProbes.patch"))
      return {{QStringLiteral("patchName"), value}};
    // volFieldValue requires select (src/functionObjects/field/fieldValues/volFieldValue)
    if (symbol == QLatin1String("volFieldValue.all"))
      return {{QStringLiteral("select"), QStringLiteral("all")}};
    // A field's minimum or maximum with its location, as 12 has no fieldMinMax: a
    // vector's by its magnitude, value is the field's kind
    if (symbol == QLatin1String("volFieldValue.min") || symbol == QLatin1String("volFieldValue.max")) {
      const QString operation = symbol.section(QLatin1Char('.'), -1);
      return {{QStringLiteral("operation"), value == QLatin1String("vector") ? operation + QStringLiteral("Mag") : operation}};
    }
    return IForkAdapter::keywordEntries(symbol, value);
  }

  QList<QPair<QString, QString>> regionSolvers(const QList<QPair<QString, QString>> &regions) const override {
    // multiRegion/CHT/heatedDuct's controlDict: each region and the module of its type
    return regions;
  }

  QString algorithmDict(const QString &algorithm) const override {
    // foamRun's modules read SIMPLE when steady (12: incompressibleFluid/pitzDailySteady)
    // and PIMPLE otherwise, PISO being PIMPLE with one outer corrector
    // (incompressibleFluid/pitzDaily)
    return algorithm == QLatin1String("simple") ? QStringLiteral("SIMPLE") : QStringLiteral("PIMPLE");
  }

  bool supports(const QString &feature) const override {
    static const QStringList kFeatures = {
        // pitzDailySteady's fvSolution has a pcorr solver
        QStringLiteral("fvSolution:pcorr"),
        // foamRun's incompressibleFluid reads momentumTransport and physicalProperties'
        // viscosityModel whatever the solver, laminar too (12: MUST_READ in
        // momentumTransportModel::readModelDict, viscosityModelNew.C; incompressibleFluid/cavity
        // has simulationType laminar), where ESI's icoFoam reads transportProperties' nu alone
        QStringLiteral("incompressibleFlow:laminarDefaults"),
        // A generalised Newtonian viscosity is momentumTransport's laminar model, with the
        // constant viscosity its nu0 (12: incompressibleFluid/offsetCylinder; the models in
        // MomentumTransportModels/momentumTransportModels/laminar/generalisedNewtonian),
        // where ESI's is transportProperties' transportModel
        QStringLiteral("rheology:laminarModel"),
        // makeLaminarModel(generalisedNewtonian) in
        // src/MomentumTransportModels/compressible/compressibleMomentumTransportModels.C, 12
        QStringLiteral("buoyantSimpleFoam:rheology:non-newtonian"),
        QStringLiteral("buoyantPimpleFoam:rheology:non-newtonian"),
        QStringLiteral("rhoSimpleFoam:rheology:non-newtonian"),
        QStringLiteral("rhoPimpleFoam:rheology:non-newtonian"),
        // Not interFoam's or multiphaseInterFoam's non-Newtonian phases: 12's VoF modules
        // have one momentum transport for the mixture, not a viscosity model per phase
        // damBreakLaminar's fvSchemes: div(phi,alpha) Gauss interfaceCompression vanLeer 1
        QStringLiteral("vof:interfaceCompression"),
    };
    return kFeatures.contains(feature);
  }

  QString missingFeatureReason(const QString &feature) const override {
    // Checked in the sources of 12 and 13
    if (feature == QLatin1String("monitor:uniformity"))
      return QStringLiteral("%1's surfaceFieldValue has no uniformity operation.").arg(releaseName());
    if (feature == QLatin1String("monitor:continuityError"))
      return QStringLiteral("%1 has no continuityError function object; the solver's log still prints the continuity errors.")
          .arg(releaseName());
    if (feature == QLatin1String("monitor:valueAverage"))
      return QStringLiteral("%1 has no valueAverage function object.").arg(releaseName());
    if (feature == QLatin1String("monitor:heatTransferCoeff"))
      return QStringLiteral("%1 has wallHeatTransferCoeff instead, which STORM does not set up yet.").arg(releaseName());
    return IForkAdapter::missingFeatureReason(feature);
  }

  // renumberMesh.C of 12 and 13
  QString renumberMeshNoFields() const override { return QStringLiteral("-noFields"); }
  // decomposePar.C of 12: -noFields
  QString decomposeMeshOnly() const override { return QStringLiteral("-noFields"); }

  QString meshConverter(const QString &format) const override {
    // applications/utilities/mesh/conversion of 12 and 13, each but ccm26ToFoam run on 12
    // (MeshImportInstallTest). ccm26ToFoam is optional, built only with libccmio. No
    // ensightToFoam or fireToFoam.
    static const QHash<QString, QString> kConverters = {
        {QStringLiteral("blockMesh"), QStringLiteral("blockMesh")},
        {QStringLiteral("ansys"), QStringLiteral("ansysToFoam")},
        {QStringLiteral("ccm"), QStringLiteral("ccm26ToFoam")},
        {QStringLiteral("cfx4"), QStringLiteral("cfx4ToFoam")},
        {QStringLiteral("fluent3D"), QStringLiteral("fluent3DMeshToFoam")},
        {QStringLiteral("fluent"), QStringLiteral("fluentMeshToFoam")},
        {QStringLiteral("gambit"), QStringLiteral("gambitToFoam")},
        {QStringLiteral("gmsh"), QStringLiteral("gmshToFoam")},
        {QStringLiteral("ideasUnv"), QStringLiteral("ideasUnvToFoam")},
        {QStringLiteral("kiva"), QStringLiteral("kivaToFoam")},
        {QStringLiteral("adventure"), QStringLiteral("mshToFoam")},
        {QStringLiteral("netgen"), QStringLiteral("netgenNeutralToFoam")},
        {QStringLiteral("plot3d"), QStringLiteral("plot3dToFoam")},
        {QStringLiteral("samm"), QStringLiteral("sammToFoam")},
        {QStringLiteral("star3"), QStringLiteral("star3ToFoam")},
        {QStringLiteral("star4"), QStringLiteral("star4ToFoam")},
        {QStringLiteral("tetgen"), QStringLiteral("tetgenToFoam")},
    };
    return kConverters.value(format);
  }
};

class UnknownAdapter : public IForkAdapter {
public:
  QString unsupportedReason() const override {
    return QStringLiteral("STORM does not recognize this OpenFOAM release. "
                          "Choose an OpenCFD/ESI release (vNNNN).");
  }
  QStringList requiredPrograms() const override { return {}; }
  QString featureExtractProgram() const override { return {}; }
  QString featureExtractDict() const override { return {}; }
  QString forkKey() const override { return {}; }
  QString name(ForkName) const override { return {}; }
  QString algorithmDict(const QString &) const override { return {}; }
  bool supports(const QString &) const override { return false; }
};

} // namespace

std::unique_ptr<IForkAdapter> IForkAdapter::create(FoamEnvironment::Variant variant, const QVersionNumber &version) {
  switch (variant) {
  case FoamEnvironment::Variant::Esi:
    return std::make_unique<EsiAdapter>(version);
  case FoamEnvironment::Variant::Foundation:
    return std::make_unique<FoundationAdapter>(version);
  case FoamEnvironment::Variant::Unknown:
    break;
  }
  return std::make_unique<UnknownAdapter>();
}

QList<QPair<QString, QString>> IForkAdapter::keywordEntries(const QString &symbol, const QString &value) const {
  // A keyword no fork changes is itself
  return {{symbol.section(QLatin1Char('.'), -1), value}};
}

QString IForkAdapter::missingFeatureReason(const QString &feature) const {
  Q_UNUSED(feature)
  if (forkKey() == QLatin1String("esi") && !m_version.isNull() && m_version < QVersionNumber(2306))
    return QStringLiteral("%1 is older than v2306, the oldest release this was checked in.").arg(releaseName());
  return QStringLiteral("%1 does not offer this.").arg(releaseName());
}

QString IForkAdapter::missingConverterReason(const QString &format) const {
  // What the other fork offers instead, as both are installed side by side
  if (format == QLatin1String("ensight") || format == QLatin1String("fire"))
    return QStringLiteral("%1 has no converter for it; OpenCFD's releases (vNNNN) have one.").arg(releaseName());
  if (format == QLatin1String("samm") || format == QLatin1String("star3"))
    return QStringLiteral("%1 has no converter for it; the Foundation's releases have one.").arg(releaseName());
  return QStringLiteral("%1 has no converter for this format.").arg(releaseName());
}

QString IForkAdapter::releaseName() const {
  if (forkKey() == QLatin1String("esi"))
    return m_version.isNull() ? QStringLiteral("OpenFOAM (OpenCFD)") : QStringLiteral("OpenFOAM v%1").arg(m_version.toString());
  if (forkKey() == QLatin1String("foundation"))
    return m_version.isNull() ? QStringLiteral("OpenFOAM (Foundation)") : QStringLiteral("OpenFOAM %1").arg(m_version.toString());
  return QStringLiteral("This OpenFOAM");
}

QString IForkAdapter::targetFile(const QString &target) const {
  if (target == QLatin1String("controlDict"))
    return QStringLiteral("system/controlDict");
  if (target == QLatin1String("fvSchemes"))
    return QStringLiteral("system/fvSchemes");
  if (target == QLatin1String("fvSolution"))
    return QStringLiteral("system/fvSolution");
  if (target == QLatin1String("MRFProperties"))
    return name(ForkName::MRFPropertiesDict);
  if (target == QLatin1String("fvModels"))
    return name(ForkName::FvModelsDict);
  return {};
}

Command IForkAdapter::solverCommand(const SolverDefinition &definition) const {
  const SolverDefinition::Executable executable = definition.executables.value(forkKey());
  Command command;
  command.program = executable.command;
  command.arguments = executable.arguments;
  command.parallelizable = true;
  return command;
}

Command IForkAdapter::postProcessCommand(const SolverDefinition &definition) const {
  Command command = solverCommand(definition);
  if (command.program == QLatin1String("foamRun"))
    command.program = QStringLiteral("foamPostProcess");
  else if (!command.program.isEmpty())
    command.arguments << QStringLiteral("-postProcess");
  command.parallelizable = false;
  return command;
}

QList<QPair<QString, QString>> IForkAdapter::applicationEntries(const SolverDefinition &definition) const {
  const SolverDefinition::Executable executable = definition.executables.value(forkKey());
  QList<QPair<QString, QString>> entries = {{QStringLiteral("application"), executable.command}};
  // foamRun -solver incompressibleFluid also reads "solver incompressibleFluid;" from
  // controlDict, as Foundation's tutorials have it
  const int solver = executable.arguments.indexOf(QStringLiteral("-solver"));
  if (solver >= 0 && solver + 1 < executable.arguments.size())
    entries.append({QStringLiteral("solver"), executable.arguments[solver + 1]});
  return entries;
}

QString foamPathProblem(const QString &path) {
  for (const QChar character : path) {
    if (character.isSpace())
      return QStringLiteral("contains spaces");
    if (character.unicode() > 126)
      return QStringLiteral("contains non-ASCII characters");
    if (character == QLatin1Char('"') || character == QLatin1Char('\''))
      return QStringLiteral("contains quotes");
  }
  return {};
}

QString foamInstallationProblem(const FoamEnvironment &environment) {
  if (!environment.found())
    return environment.error();
  if (const QString problem = foamPathProblem(environment.root()); !problem.isEmpty())
    return QStringLiteral("OpenFOAM cannot run from %1, which %2. Move it to a folder without them.")
        .arg(environment.root(), problem);

  const auto adapter = IForkAdapter::create(environment.variant(), environment.version());
  const QString reason = adapter->unsupportedReason();
  if (!reason.isEmpty())
    return QStringLiteral("Unsupported OpenFOAM at %1:\n%2").arg(environment.root(), reason);

  QStringList missing;
  const QStringList programs = adapter->requiredPrograms();
  for (const QString &program : programs) {
    if (environment.programPath(program).isEmpty())
      missing << program;
  }
  if (!missing.isEmpty())
    return QStringLiteral("Incomplete OpenFOAM at %1:\nnot found: %2\nIs it fully built?")
        .arg(environment.root(), missing.join(QStringLiteral(", ")));
  return {};
}
