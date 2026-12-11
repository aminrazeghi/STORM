#ifndef FORKADAPTER_H
#define FORKADAPTER_H

#include "../FoamEnvironment.h"
#include "Command.h"

#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVersionNumber>

#include <memory>

struct SolverDefinition;
class DictNode;

// A name that differs between forks or versions
enum class ForkName {
  // constant/transportProperties | constant/physicalProperties
  TransportDict,
  // constant/turbulenceProperties | constant/momentumTransport
  MomentumTransportDict,
  // constant/thermophysicalProperties | constant/physicalProperties
  ThermophysicalPropertiesDict,
  // none | constant/thermophysicalTransport
  ThermophysicalTransportDict,
  // The heat of formation in ThermophysicalPropertiesDict's thermodynamics: Hf | hf
  HeatOfFormationKey,
  // transportModel | viscosityModel
  ViscosityModelKey,
  // Newtonian | constant: the constant-viscosity model in TransportDict
  NewtonianViscosity,
  // RASModel | model
  RasModelKey,
  // LESModel | model
  LesModelKey,
  // generalizedNewtonian | generalisedNewtonian
  GeneralisedNewtonianModel,
  // The phases of VoF and their surface tension:
  // constant/transportProperties | constant/phaseProperties
  VoFPhasesDict,
  // Each phase's own properties: none (in VoFPhasesDict) | constant/physicalProperties,
  // to which ".<phase>" is added
  PhasePropertiesDict,
  // constant/MRFProperties in both
  MRFPropertiesDict,
  // Sources such as porosity: constant/fvOptions | constant/fvModels
  FvModelsDict,
  // The regions of a multi-region case: constant/regionProperties | none (regionSolvers
  // in controlDict)
  RegionPropertiesDict,
  // A sphereToCell's centre: origin | centre
  SphereCentreKey,
};

/**
 * IForkAdapter — everything that differs between OpenFOAM distributions and their
 * versions. Case generation and execution ask this rather than checking the
 * distribution themselves: no other class branches on the fork.
 */
class IForkAdapter {
public:
  virtual ~IForkAdapter() = default;

  // version is the installation's, or empty for the newest this adapter knows
  static std::unique_ptr<IForkAdapter> create(FoamEnvironment::Variant variant, const QVersionNumber &version = {});

  // ── The installation ──
  // Empty when STORM's workflow can use this distribution
  virtual QString unsupportedReason() const = 0;
  // The programs the workflow runs
  virtual QStringList requiredPrograms() const = 0;
  // The utility that extracts a surface's feature edges, and its dictionary
  virtual QString featureExtractProgram() const = 0;
  virtual QString featureExtractDict() const = 0;

  // ── Solvers ──
  // Which "executable" entry of solvers.json applies: "esi" or "foundation"
  virtual QString forkKey() const = 0;
  QVersionNumber version() const { return m_version; }
  // How this fork runs the solver, or an empty program if solvers.json has no entry
  Command solverCommand(const SolverDefinition &definition) const;
  // Running controlDict's function objects on the saved times, without solving: ESI's
  // "<solver> -postProcess" (v2606), Foundation's "foamPostProcess -solver <module>" (12)
  Command postProcessCommand(const SolverDefinition &definition) const;
  // The entries of controlDict that name the solver: application, and solver where
  // the program is foamRun with a solver module
  virtual QList<QPair<QString, QString>> applicationEntries(const SolverDefinition &definition) const;
  // A file, keyword, or model name; empty where this fork has no such thing
  virtual QString name(ForkName name) const = 0;
  // The fvSolution block of a pressure–velocity algorithm: simple, piso, or pimple
  virtual QString algorithmDict(const QString &algorithm) const = 0;
  // A boundary condition's name in this fork, from the name STORM uses for it
  virtual QString bcName(const QString &bc) const { return bc; }
  // The entries a fork keyword of the catalogs ("@scalarTransport.D") stands for in this
  // fork, given its value: one key in one fork, several or another in the next
  virtual QList<QPair<QString, QString>> keywordEntries(const QString &symbol, const QString &value) const;
  // multiphaseInterFoam's contact angle on a wall, theta degrees between every pair of
  // phases, through the phase listed first (180 - theta through the other), written into the
  // condition of phase's fraction (alphaContactAngle): ESI's thetaProperties of every pair,
  // Foundation's contactAngleProperties of every other phase
  virtual void writeContactAngles(DictNode &, const QString &, const QStringList &, double) const {}
  // Refinement where field lies between its lower and upper levels (dynamicMeshDict), from
  // the vof module's options: ESI's dynamicRefineFvMesh, with the fluxes it re-interpolates
  // (fluxes: "none" for each), Foundation's topoChanger refiner
  virtual void writeRefinement(DictNode &, const QString &, const QJsonObject &, const QStringList &) const {}
  // The file an addon contributes to: controlDict, fvSchemes, fvSolution,
  // MRFProperties, or fvModels; empty for an unknown target
  QString targetFile(const QString &target) const;
  // controlDict's regionSolvers of a multi-region case, region name → the solver
  // module of its type ("fluid" or "solid"); empty where controlDict has none
  virtual QList<QPair<QString, QString>> regionSolvers(const QList<QPair<QString, QString>> &regions) const {
    Q_UNUSED(regions)
    return {};
  }
  // Whether a version-dependent feature exists here: "fvSolution:pcorr", or a ◐ tag
  // of solvers.json as "<solverId>:<facet>:<tag>"
  virtual bool supports(const QString &feature) const = 0;
  // Why this OpenFOAM lacks a feature supports() denies, for people: "OpenFOAM 12's
  // surfaceFieldValue has no uniformity operation."
  virtual QString missingFeatureReason(const QString &feature) const;
  // "OpenFOAM v2606", "OpenFOAM 12"
  QString releaseName() const;

  // ── Meshing utilities ──
  // renumberMesh's option that leaves the fields alone, as STORM's 0/ files are uniform
  // and hash-protected; empty where it has none, and the fields are renumbered too
  virtual QString renumberMeshNoFields() const { return {}; }
  // decomposePar's switch to decompose the mesh alone: meshing's decomposition must not read
  // 0/, whose fields name the finished mesh's patches, not the background block's
  virtual QString decomposeMeshOnly() const { return {}; }

  // ── Importing meshes ──
  // The program that converts a mesh format of MeshImport ("gmsh", "star3") into the
  // case, or empty where this fork has none
  virtual QString meshConverter(const QString &format) const {
    Q_UNUSED(format)
    return {};
  }
  // Why this fork has no converter for a format, for people
  QString missingConverterReason(const QString &format) const;

protected:
  QVersionNumber m_version;
};

/**
 * Why STORM's workflow cannot use this installation, or an empty string if it
 * can. Separates a broken installation from a working but unsupported one.
 */
QString foamInstallationProblem(const FoamEnvironment &environment);

/** Why OpenFOAM cannot use this path, or empty: it cannot read paths with spaces
 *  or non-ASCII characters. For messages like "<path> contains spaces". */
QString foamPathProblem(const QString &path);

#endif // !FORKADAPTER_H
