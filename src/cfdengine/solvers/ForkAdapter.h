#ifndef FORKADAPTER_H
#define FORKADAPTER_H

#include "../FoamEnvironment.h"
#include "Command.h"

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVersionNumber>

#include <memory>

struct SolverDefinition;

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
  // Empty when Ryujin's workflow can use this distribution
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
  // The entries of controlDict that name the solver: application, and solver where
  // the program is foamRun with a solver module
  virtual QList<QPair<QString, QString>> applicationEntries(const SolverDefinition &definition) const;
  // A file, keyword, or model name; empty where this fork has no such thing
  virtual QString name(ForkName name) const = 0;
  // The fvSolution block of a pressure–velocity algorithm: simple, piso, or pimple
  virtual QString algorithmDict(const QString &algorithm) const = 0;
  // A boundary condition's name in this fork, from the name Ryujin uses for it
  virtual QString bcName(const QString &bc) const { return bc; }
  // Whether a version-dependent feature exists here: "fvSolution:pcorr", or a ◐ tag
  // of solvers.json as "<solverId>:<facet>:<tag>"
  virtual bool supports(const QString &feature) const = 0;

protected:
  QVersionNumber m_version;
};

/**
 * Why Ryujin's workflow cannot use this installation, or an empty string if it
 * can. Separates a broken installation from a working but unsupported one.
 */
QString foamInstallationProblem(const FoamEnvironment &environment);

/** Why OpenFOAM cannot use this path, or empty: it cannot read paths with spaces
 *  or non-ASCII characters. For messages like "<path> contains spaces". */
QString foamPathProblem(const QString &path);

#endif // !FORKADAPTER_H
