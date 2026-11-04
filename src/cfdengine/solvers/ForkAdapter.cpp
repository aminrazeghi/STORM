#include "ForkAdapter.h"

#include "SolverDefinition.h"

#include <QHash>

namespace {

// OpenCFD/ESI releases (vNNNN)
class EsiAdapter : public IForkAdapter {
public:
  explicit EsiAdapter(const QVersionNumber &version) { m_version = version; }

  QString unsupportedReason() const override { return {}; }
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
    case ForkName::ViscosityModelKey: return QStringLiteral("transportModel");                   // pitzDaily
    case ForkName::NewtonianViscosity: return QStringLiteral("Newtonian");                        // pitzDaily
    case ForkName::RasModelKey: return QStringLiteral("RASModel");                               // pitzDaily
    case ForkName::LesModelKey: return QStringLiteral("LESModel");                               // pisoFoam/LES/pitzDaily
    // src/TurbulenceModels/turbulenceModels/laminar/generalizedNewtonian, v2306 to v2606
    case ForkName::GeneralisedNewtonianModel: return QStringLiteral("generalizedNewtonian");
    }
    return {};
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
        // TODO(verify): multiphaseInterFoam's phases take a viscosityModel each
        // (applications/solvers/multiphase/multiphaseInterFoam/multiphaseMixture/phase);
        // not yet run with a non-Newtonian one
    };
    const auto it = kSince.constFind(feature);
    return it != kSince.cend() && (m_version.isNull() || m_version >= *it);
  }
};

// Foundation releases from 11 on, where foamRun with a solver module replaces the
// application solvers. Releases up to 10 have the classic names and are not handled.
class FoundationAdapter : public IForkAdapter {
public:
  explicit FoundationAdapter(const QVersionNumber &version) { m_version = version; }

  // Meshing still uses ESI's utilities, such as surfaceFeatureExtract, so the
  // workflow cannot run here yet; names below serve case generation
  QString unsupportedReason() const override {
    return QStringLiteral("Ryujin does not support OpenFOAM Foundation releases yet. "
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
    case ForkName::ViscosityModelKey: return QStringLiteral("viscosityModel");                     // pitzDailySteady
    case ForkName::NewtonianViscosity: return QStringLiteral("constant");                          // pitzDailySteady
    case ForkName::RasModelKey: return QStringLiteral("model");                                    // pitzDailySteady
    case ForkName::LesModelKey: return QStringLiteral("model");                                    // pitzDailyLES
    // src/MomentumTransportModels/momentumTransportModels/laminar/generalisedNewtonian, 12
    case ForkName::GeneralisedNewtonianModel: return QStringLiteral("generalisedNewtonian");
    }
    return {};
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
        // makeLaminarModel(generalisedNewtonian) in
        // src/MomentumTransportModels/compressible/compressibleMomentumTransportModels.C, 12
        QStringLiteral("buoyantSimpleFoam:rheology:non-newtonian"),
        QStringLiteral("buoyantPimpleFoam:rheology:non-newtonian"),
        QStringLiteral("rhoSimpleFoam:rheology:non-newtonian"),
        QStringLiteral("rhoPimpleFoam:rheology:non-newtonian"),
        // TODO(verify): incompressibleMultiphaseVoF with a generalisedNewtonian phase
    };
    return kFeatures.contains(feature);
  }
};

class UnknownAdapter : public IForkAdapter {
public:
  QString unsupportedReason() const override {
    return QStringLiteral("Ryujin does not recognize this OpenFOAM release. "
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

Command IForkAdapter::solverCommand(const SolverDefinition &definition) const {
  const SolverDefinition::Executable executable = definition.executables.value(forkKey());
  Command command;
  command.program = executable.command;
  command.arguments = executable.arguments;
  command.parallelizable = true;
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
