#include "FakeFoamInstall.h"
#include "SolverCases.h"

#include "cfdengine/CaseWriter.h"
#include "cfdengine/DictRenderer.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/InitializationSurfaces.h"
#include "cfdengine/PolyMeshFiles.h"
#include "cfdengine/StlFile.h"
#include "cfdengine/solvers/Selector.h"
#include "cfdengine/solvers/BlueprintInterpreter.h"
#include "cfdengine/solvers/SolverRegistry.h"
#include "cfdengine/solvers/catalog/Catalog.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>

using namespace cases;

namespace {

// pitzDaily with a passive scalar s
CaseSetup pitzDailyWithScalar() {
  CaseSetup setup = pitzDaily("kEpsilon");
  setup.tree.regions.first().collections["addons.passiveScalar"] = {"s"};
  return setup;
}

QString text(const DictBuilder &builder, const QString &path) {
  const DictFile *file = builder.find(path);
  return file ? QString::fromUtf8(renderFoamDictionary(*file)) : QString();
}

} // namespace

TEST(CaseSliceTest, SimpleFoamWithAPassiveScalar) {
  SolverRegistry registry;
  for (const auto &adapter : {esi(), foundation()}) {
    const bool onEsi = adapter->forkKey() == QLatin1String("esi");
    const auto solver = registry.createSolver("simpleFoam", *adapter);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(solver->interpret(pitzDailyWithScalar()), builder);
    ASSERT_FALSE(hasErrors(issues)) << issues.first().message.toStdString();
    const QStringList files = onEsi ? QStringList{"constant/transportProperties", "constant/turbulenceProperties"}
                                    : QStringList{"constant/physicalProperties", "constant/momentumTransport"};
    EXPECT_EQ(builder.paths(), sorted(files + QStringList{"0/U", "0/p", "0/k", "0/epsilon", "0/nut", "0/s", "system/controlDict",
                                                          "system/fvSchemes", "system/fvSolution"}));
    // The scalar's function object, its scheme and solver, and its field
    EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "s"}, "type"), QStringLiteral("scalarTransport"));
    EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "s"}, "field"), QStringLiteral("s"));
    EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "s"}, "D"), QStringLiteral("1e-05"));
    EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "s"}, "diffusivity"), onEsi ? QString() : QStringLiteral("constant"));
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,s)"), QStringLiteral("Gauss limitedLinear 1"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "s"}, "solver"), QStringLiteral("smoothSolver"));
    EXPECT_EQ(entry(builder, "0/s", {"boundaryField", "inlet"}, "value"), QStringLiteral("uniform 1"));
    EXPECT_EQ(entry(builder, "0/s", {"boundaryField", "outlet"}, "type"), QStringLiteral("zeroGradient"));
    EXPECT_EQ(entry(builder, "0/s", {"boundaryField", "frontAndBack"}, "type"), QStringLiteral("empty"));
    EXPECT_EQ(entry(builder, "0/s", {}, "dimensions"), QStringLiteral("[0 0 0 0 0 0 0]"));
    EXPECT_EQ(entry(builder, "system/controlDict", {}, "writeFormat"), QStringLiteral("binary"));
  }
}

TEST(CaseSliceTest, TheProjectsWriteSettingsAreControlDicts) {
  SolverRegistry registry;
  // The solver keeps a reference to the adapter, so it must outlive it
  const auto adapter = esi();
  const auto solver = registry.createSolver("simpleFoam", *adapter);
  CaseSetup setup = pitzDaily("kEpsilon");
  setup.values.set(QStringLiteral("case/write/writeFormat"), QStringLiteral("ascii"));
  setup.values.set(QStringLiteral("case/write/writeCompression"), QStringLiteral("on"));
  setup.values.set(QStringLiteral("case/write/timePrecision"), 9);
  setup.values.set(QStringLiteral("case/write/purgeWrite"), 3);
  setup.values.set(QStringLiteral("case/write/runTimeModifiable"), false);
  // Not one it can take: the default
  setup.values.set(QStringLiteral("case/write/timeFormat"), QStringLiteral("hex"));
  DictBuilder builder;
  ASSERT_FALSE(hasErrors(solver->generate(solver->interpret(setup), builder)));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "writeFormat"), QStringLiteral("ascii"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "writeCompression"), QStringLiteral("on"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "timePrecision"), QStringLiteral("9"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "purgeWrite"), QStringLiteral("3"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "runTimeModifiable"), QStringLiteral("false"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "timeFormat"), QStringLiteral("general"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "writePrecision"), QStringLiteral("6"));
}

TEST(CaseSliceTest, TurbulenceInletsAndOneEntryPerEquation) {
  SolverRegistry registry;
  CaseSetup setup = pitzDaily("kOmegaSST");
  setup.values.set("regions/fluid/patches/inlet/U/type", "massFlowRateInletVelocity");
  setup.values.set("regions/fluid/patches/inlet/k/type", "uniformFixedValue");
  setup.values.set("regions/fluid/patches/inlet/omega/type", "turbulentInlet");
  setup.values.set("regions/fluid/patches/outlet/k/type", "zeroGradient");
  for (const auto &adapter : {esi(), foundation()}) {
    const auto solver = registry.createSolver("simpleFoam", *adapter);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(solver->interpret(setup), builder);
    ASSERT_FALSE(hasErrors(issues)) << issues.first().message.toStdString();
    // The mass flow with the material's density, which an incompressible solver lacks
    EXPECT_EQ(entry(builder, "0/U", {"boundaryField", "inlet"}, "type"), QStringLiteral("flowRateInletVelocity"));
    EXPECT_EQ(entry(builder, "0/U", {"boundaryField", "inlet"}, "massFlowRate"), QStringLiteral("1"));
    EXPECT_EQ(entry(builder, "0/U", {"boundaryField", "inlet"}, "rhoInlet"), QStringLiteral("1"));
    // Each field's own defaults: k 1e-2, omega 1
    EXPECT_EQ(entry(builder, "0/k", {"boundaryField", "inlet"}, "type"), QStringLiteral("uniformFixedValue"));
    EXPECT_EQ(entry(builder, "0/k", {"boundaryField", "inlet"}, "uniformValue"), QStringLiteral("0.01"));
    EXPECT_EQ(entry(builder, "0/omega", {"boundaryField", "inlet"}, "type"), QStringLiteral("turbulentInlet"));
    EXPECT_EQ(entry(builder, "0/omega", {"boundaryField", "inlet"}, "referenceField"), QStringLiteral("uniform 1"));
    EXPECT_EQ(entry(builder, "0/omega", {"boundaryField", "inlet"}, "fluctuationScale"), QStringLiteral("0.1"));
    EXPECT_EQ(entry(builder, "0/omega", {"boundaryField", "inlet"}, "value"), QStringLiteral("uniform 1"));
    // k and omega apart, in residualControl and relaxation alike
    EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE", "residualControl"}, "k"), QStringLiteral("0.0001"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE", "residualControl"}, "omega"), QStringLiteral("0.0001"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE", "residualControl"}, "\"(k|omega)\""), QString());
    EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "U"), QStringLiteral("0.75"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "omega"), QStringLiteral("0.5"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "\".*\""), QString());
  }
}

TEST(CaseSliceTest, InterFoamBreaksADam) {
  SolverRegistry registry;
  // ESI: as multiphase/interFoam/laminar/damBreak/damBreak has it
  const auto onEsi = esi();
  const auto inter = registry.createSolver("interFoam", *onEsi);
  const EffectiveCase effective = inter->interpret(damBreak());
  DictBuilder builder;
  const QList<Issue> issues = inter->generate(effective, builder);
  ASSERT_FALSE(hasErrors(issues)) << issues.first().message.toStdString();
  EXPECT_EQ(builder.paths(), sorted({"0.orig/U", "0.orig/p_rgh", "0.orig/alpha.water", "constant/g", "constant/transportProperties",
                                     "constant/turbulenceProperties", "system/controlDict", "system/fvSchemes",
                                     "system/fvSolution", "system/setFieldsDict"}));
  EXPECT_EQ(entry(builder, "constant/transportProperties", {}, "phases"), QStringLiteral("(water air)"));
  EXPECT_EQ(entry(builder, "constant/transportProperties", {"water"}, "transportModel"), QStringLiteral("Newtonian"));
  EXPECT_EQ(entry(builder, "constant/transportProperties", {"water"}, "nu"), QStringLiteral("1e-06"));
  EXPECT_EQ(entry(builder, "constant/transportProperties", {"water"}, "rho"), QStringLiteral("1000"));
  EXPECT_EQ(entry(builder, "constant/transportProperties", {"air"}, "nu"), QStringLiteral("1.48e-05"));
  EXPECT_EQ(entry(builder, "constant/transportProperties", {}, "sigma"), QStringLiteral("0.07"));
  EXPECT_FALSE(node(builder, "constant/transportProperties", {})->contains("transportModel"));
  EXPECT_EQ(entry(builder, "constant/turbulenceProperties", {}, "simulationType"), QStringLiteral("laminar"));
  EXPECT_EQ(entry(builder, "constant/g", {}, "value"), QStringLiteral("(0 -9.81 0)"));
  EXPECT_EQ(builder.find("constant/g")->foamClass, QStringLiteral("uniformDimensionedVectorField"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "application"), QStringLiteral("interFoam"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "maxAlphaCo"), QStringLiteral("1"));
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(rhoPhi,U)"), QStringLiteral("Gauss linearUpwind grad(U)"));
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phirb,alpha)"), QStringLiteral("Gauss linear"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "\"alpha.water.*\""}, "cAlpha"), QStringLiteral("1"));
  EXPECT_EQ(node(builder, "system/fvSolution", {"solvers", "\"alpha.water.*Final\""}), nullptr);
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "p_rghFinal"}, "relTol"), QStringLiteral("0"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"PIMPLE"}, "momentumPredictor"), QStringLiteral("no"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"PIMPLE"}, "nCorrectors"), QStringLiteral("3"));
  EXPECT_EQ(entry(builder, "0.orig/U", {"boundaryField", "atmosphere"}, "type"), QStringLiteral("pressureInletOutletVelocity"));
  EXPECT_EQ(entry(builder, "0.orig/U", {"boundaryField", "leftWall"}, "type"), QStringLiteral("noSlip"));
  EXPECT_EQ(entry(builder, "0.orig/p_rgh", {"boundaryField", "atmosphere"}, "type"), QStringLiteral("prghTotalPressure"));
  EXPECT_EQ(entry(builder, "0.orig/p_rgh", {"boundaryField", "lowerWall"}, "type"), QStringLiteral("fixedFluxPressure"));
  EXPECT_EQ(entry(builder, "0.orig/p_rgh", {}, "dimensions"), QStringLiteral("[1 -1 -2 0 0 0 0]"));
  EXPECT_EQ(entry(builder, "0.orig/alpha.water", {"boundaryField", "atmosphere"}, "type"), QStringLiteral("inletOutlet"));
  EXPECT_EQ(entry(builder, "0.orig/alpha.water", {"boundaryField", "atmosphere"}, "inletValue"), QStringLiteral("uniform 0"));
  EXPECT_EQ(entry(builder, "0.orig/alpha.water", {"boundaryField", "defaultFaces"}, "type"), QStringLiteral("empty"));
  EXPECT_TRUE(text(builder, "system/setFieldsDict")
                  .contains("defaultFieldValues\n(\n    volScalarFieldValue alpha.water 0\n);\n\nregions\n(\n    boxToCell\n    {\n"
                            "        box             (0 0 -1) (0.1461 0.292 1);\n        fieldValues\n        (\n"
                            "            volScalarFieldValue alpha.water 1\n        );\n    }\n);"))
      << text(builder, "system/setFieldsDict").toStdString();
  QList<Command> steps = inter->runSteps(effective);
  // Each patch's type first (StepPipelineTest.PatchTypesFollowTheRoles)
  steps.removeIf([](const Command &command) { return command.program == QLatin1String("foamDictionary"); });
  EXPECT_EQ(steps, (QList<Command>{{"restore0Dir", {}, {}, false}, {"setFields", {"-time", "0"}, {}, false}, {"interFoam", {}, {}, false}}));

  // Foundation 12: as incompressibleVoF/damBreakLaminar has it
  const auto onFoundation = foundation();
  const auto vof = registry.createSolver("interFoam", *onFoundation);
  DictBuilder foundationFiles;
  ASSERT_FALSE(hasErrors(vof->generate(vof->interpret(damBreak()), foundationFiles)));
  EXPECT_EQ(foundationFiles.paths(), sorted({"0.orig/U", "0.orig/p_rgh", "0.orig/alpha.water", "constant/g", "constant/phaseProperties",
                                             "constant/physicalProperties.air", "constant/physicalProperties.water",
                                             "constant/momentumTransport", "system/controlDict", "system/fvSchemes",
                                             "system/fvSolution", "system/setFieldsDict"}));
  EXPECT_EQ(entry(foundationFiles, "constant/phaseProperties", {}, "phases"), QStringLiteral("(water air)"));
  EXPECT_EQ(entry(foundationFiles, "constant/phaseProperties", {}, "sigma"), QStringLiteral("0.07"));
  EXPECT_EQ(entry(foundationFiles, "constant/physicalProperties.water", {}, "viscosityModel"), QStringLiteral("constant"));
  EXPECT_EQ(entry(foundationFiles, "constant/physicalProperties.air", {}, "rho"), QStringLiteral("1"));
  EXPECT_EQ(entry(foundationFiles, "system/controlDict", {}, "solver"), QStringLiteral("incompressibleVoF"));
  EXPECT_EQ(entry(foundationFiles, "system/fvSchemes", {"divSchemes"}, "div(phi,alpha)"),
            QStringLiteral("Gauss interfaceCompression vanLeer 1"));
  EXPECT_FALSE(node(foundationFiles, "system/fvSolution", {"solvers", "\"alpha.water.*\""})->contains("cAlpha"));
}

// icoFoam is laminar and Newtonian with nothing to choose: no turbulence or viscosity
// model, and in ESI no file for them (icoFoam/cavity); Foundation's incompressibleFluid
// still reads both, so they are written laminar and constant (12: incompressibleFluid/cavity)
TEST(CaseSliceTest, IcoFoamIsLaminarWithTheViscosityAlone) {
  SolverRegistry registry;
  const SolverDefinition *definition = registry.definition("icoFoam");
  ASSERT_NE(definition, nullptr);
  EXPECT_EQ(definition->modules(), QStringList{"incompressibleFlow"});
  EXPECT_EQ(definition->blueprint.initializationFields, (QStringList{"U", "p"}));

  // A turbulence model set for another solver is dormant, and wall functions with it
  CaseSetup setup = cavity();
  setup.values.set(ScopePath::moduleOption("fluid", "turbulence", "model"), "kOmegaSST");
  setup.values.set(ScopePath::moduleOption("fluid", "rheology", "model"), "CrossPowerLaw");
  const auto adapter = esi();
  const auto ico = registry.createSolver("icoFoam", *adapter);
  const EffectiveCase effective = ico->interpret(setup);
  EXPECT_FALSE(effective.applies("regions/fluid/modules/turbulence/model"));
  EXPECT_FALSE(effective.applies("regions/fluid/modules/rheology/model"));
  EXPECT_EQ(sorted(effective.regions.first().fieldNames()), (QStringList{"U", "p"}));
  DictBuilder builder;
  ASSERT_FALSE(hasErrors(ico->generate(effective, builder)));
  EXPECT_EQ(entry(builder, "constant/transportProperties", {}, "nu"), QStringLiteral("0.01"));
  EXPECT_FALSE(node(builder, "constant/transportProperties", {})->contains("transportModel"));
  EXPECT_FALSE(builder.contains("constant/turbulenceProperties"));
  EXPECT_FALSE(builder.contains("0/nut"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "application"), QStringLiteral("icoFoam"));
  EXPECT_EQ(entry(builder, "0/U", {"boundaryField", "movingWall"}, "value"), QStringLiteral("uniform (1 0 0)"));

  const auto onFoundation = foundation();
  const auto foamRun = registry.createSolver("icoFoam", *onFoundation);
  DictBuilder foundationFiles;
  ASSERT_FALSE(hasErrors(foamRun->generate(foamRun->interpret(setup), foundationFiles)));
  EXPECT_EQ(entry(foundationFiles, "system/controlDict", {}, "solver"), QStringLiteral("incompressibleFluid"));
  EXPECT_EQ(entry(foundationFiles, "constant/momentumTransport", {}, "simulationType"), QStringLiteral("laminar"));
  EXPECT_EQ(entry(foundationFiles, "constant/physicalProperties", {}, "viscosityModel"), QStringLiteral("constant"));
  EXPECT_EQ(entry(foundationFiles, "constant/physicalProperties", {}, "nu"), QStringLiteral("0.01"));

  // Wall shear stress needs a turbulence model object, which ESI's icoFoam has none of;
  // y+ a RANS or LES model
  CaseSetup monitored = cavity();
  monitored.tree.regions.first().collections["addons.wallShearStress"] = {"shear"};
  monitored.tree.regions.first().collections["addons.yPlus"] = {"yPlus1"};
  monitored.values.set("regions/fluid/addons.wallShearStress/shear/patches", QJsonArray{"fixedWalls"});
  const EffectiveCase withMonitors = ico->interpret(monitored);
  QStringList unwritten;
  for (const Issue &issue : withMonitors.issues) {
    if (issue.message.contains(" is not written: "))
      unwritten << issue.message;
  }
  ASSERT_EQ(unwritten.size(), 2) << unwritten.join('\n').toStdString();
  EXPECT_TRUE(unwritten.first().contains("turbulence")) << unwritten.first().toStdString();
  EXPECT_TRUE(withMonitors.regions.first().addons.isEmpty());
}

// The PISO and PIMPLE blocks of each fork, and whether the solver adjusts its time step:
// icoFoam and pisoFoam keep deltaT (no setDeltaT in their v2606 sources; 12's cavity and
// pitzDailyLES fix it too), pimpleFoam adjusts it by maxCo (pitzDaily in both forks)
TEST(CaseSliceTest, TransientSolversWriteTheirAlgorithmAndTimeStep) {
  SolverRegistry registry;
  struct Expected {
    const char *solver;
    const char *esiBlock;
    bool outerCorrectors;
    bool adjustable;
  };
  for (const Expected &expected : {Expected{"icoFoam", "PISO", false, false}, Expected{"pisoFoam", "PISO", false, false},
                                   Expected{"pimpleFoam", "PIMPLE", true, true}}) {
    SCOPED_TRACE(expected.solver);
    EXPECT_EQ(registry.definition(expected.solver)->adjustableTimeStep(), expected.adjustable);
    const CaseSetup setup = cavity();
    for (const auto &adapter : {esi(), foundation()}) {
      const bool onEsi = adapter->forkKey() == QLatin1String("esi");
      SCOPED_TRACE(adapter->forkKey().toStdString());
      const auto solver = registry.createSolver(expected.solver, *adapter);
      DictBuilder builder;
      ASSERT_FALSE(hasErrors(solver->generate(solver->interpret(setup), builder)));
      // Foundation's incompressibleFluid reads PIMPLE whatever the solver was
      const QString block = onEsi ? QString::fromLatin1(expected.esiBlock) : QStringLiteral("PIMPLE");
      const DictNode *algorithm = node(builder, "system/fvSolution", {block});
      ASSERT_NE(algorithm, nullptr) << block.toStdString();
      EXPECT_EQ(entry(builder, "system/fvSolution", {block}, "nCorrectors"), QStringLiteral("2"));
      EXPECT_EQ(entry(builder, "system/fvSolution", {block}, "nNonOrthogonalCorrectors"), QStringLiteral("0"));
      EXPECT_EQ(algorithm->contains("nOuterCorrectors"), expected.outerCorrectors);
      // A closed box: the pressure's level at a cell
      EXPECT_EQ(entry(builder, "system/fvSolution", {block}, "pRefCell"), QStringLiteral("0"));
      EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "pFinal"}, "relTol"), QStringLiteral("0"));
      EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "U"), QStringLiteral("1"));
      EXPECT_EQ(entry(builder, "system/fvSchemes", {"ddtSchemes"}, "default"), QStringLiteral("Euler"));
      const DictNode *control = node(builder, "system/controlDict", {});
      EXPECT_EQ(entry(builder, "system/controlDict", {}, "deltaT"), QStringLiteral("0.005"));
      EXPECT_EQ(control->contains("adjustTimeStep"), expected.adjustable);
      EXPECT_EQ(control->contains("maxCo"), expected.adjustable);
      EXPECT_EQ(entry(builder, "system/controlDict", {}, "writeControl"),
                expected.adjustable ? QStringLiteral("adjustableRunTime") : QStringLiteral("runTime"));
      if (expected.adjustable)
        EXPECT_EQ(entry(builder, "system/controlDict", {}, "adjustTimeStep"), QStringLiteral("yes"));
    }
  }
}

namespace {

// Writes the case into a temporary directory with the tutorial's blockMeshDict, and runs
// blockMesh and its steps with this installation
// meshCommands, where given, make the mesh instead (no blockMeshDict is copied then)
void runCase(const QString &bashrc, FoamEnvironment::Variant variant, const QString &solverId, const CaseSetup &setup,
             const QString &tutorial, const QString &expected, const QString &projectDirectory = {},
             const QList<Command> &meshCommands = {}, const std::function<void(const QDir &)> &check = {}) {
  FoamEnvironment environment(bashrc);
  ASSERT_TRUE(environment.found()) << environment.error().toStdString();
  ASSERT_EQ(environment.variant(), variant);
  const auto adapter = IForkAdapter::create(variant, environment.version());
  SolverRegistry registry;
  const auto solver = registry.createSolver(solverId, *adapter);
  const EffectiveCase effective = solver->interpret(setup);
  DictBuilder builder;
  const QList<Issue> issues = solver->generate(effective, builder);
  ASSERT_FALSE(hasErrors(issues)) << issues.first().message.toStdString();

  QTemporaryDir dir;
  QString error;
  ASSERT_TRUE(writeDictionaries(dir.path(), builder, &error)) << error.toStdString();
  // The project's STLs the selectors read, as writing the case copies them
  if (!projectDirectory.isEmpty()) {
    const QList<Issue> surfaceIssues = InitializationSurfaces::check(effective, projectDirectory);
    ASSERT_FALSE(hasErrors(surfaceIssues)) << surfaceIssues.first().message.toStdString();
    ASSERT_TRUE(InitializationSurfaces::copy(effective, projectDirectory, dir.path(), &error)) << error.toStdString();
  }
  if (meshCommands.isEmpty()) {
    const QString blockMeshDict = QDir::isAbsolutePath(tutorial) ? tutorial + "/system/blockMeshDict"
                                                                : QDir(environment.root()).filePath("tutorials/" + tutorial + "/system/blockMeshDict");
    ASSERT_TRUE(QFile::copy(blockMeshDict, dir.filePath("system/blockMeshDict"))) << blockMeshDict.toStdString();
  }

  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  QList<Command> steps = meshCommands.isEmpty() ? QList<Command>{{"blockMesh", {}, {}, false}} : meshCommands;
  steps += solver->runSteps(effective);
  for (const Command &step : steps) {
    // STORM's own step: 0 from 0.orig, where setFields or potentialFoam rewrites it
    if (step.restoresInitialFields()) {
      ASSERT_TRUE(restoreInitialFields(dir.path(), &error)) << error.toStdString();
      continue;
    }
    ASSERT_TRUE(runner.run(step.program, step.arguments, dir.path()));
    ASSERT_TRUE(pumpUntil([&] { return !runner.isRunning(); }, 300000));
    ASSERT_EQ(runner.state(), FoamJobRunner::State::Completed)
        << step.program.toStdString() << ": " << readFile(runner.logFilePath()).right(2000).toStdString();
  }
  EXPECT_TRUE(QFile::exists(dir.filePath(expected))) << expected.toStdString();
  if (check)
    check(QDir(dir.path()));
  // A mesh written with a time: refined as it ran, so more cells than it started with
  if (expected.endsWith(QLatin1String("/polyMesh/owner"))) {
    const qint64 before = PolyMeshFiles::cells(dir.filePath("constant/polyMesh"));
    const qint64 after = PolyMeshFiles::cells(QFileInfo(dir.filePath(expected)).path());
    EXPECT_GT(after, before) << expected.toStdString();
  }
  // What the monitors wrote
  if (solverId == QLatin1String("laplacianFoam")) {
    for (const char *output : {"postProcessing/core/0/T", "postProcessing/meanT/0"})
      EXPECT_TRUE(QFileInfo::exists(dir.filePath(output))) << output << " in " << QDir(dir.filePath("postProcessing")).entryList().join(' ').toStdString();
  }
  // (pitzDaily's monitors; a case checked by its own check has others)
  if (solverId == QLatin1String("simpleFoam") && !check) {
    for (const char *output : {"postProcessing/probes1/0/p", "postProcessing/wallForces/0", "postProcessing/midPlane/5",
                               "5/static(p)"})
      EXPECT_TRUE(QFileInfo::exists(dir.filePath(output))) << output << " in " << QDir(dir.filePath("postProcessing")).entryList().join(' ').toStdString();
  }
}

// With every monitor, pressure in Pa, and an overridden scheme
CaseSetup shortScalarRun() {
  CaseSetup setup = pitzDailyWithScalar();
  RegionScope &region = setup.tree.regions.first();
  region.collections["addons.probes"] = {"probes1"};
  region.collections["addons.slice"] = {"midPlane"};
  region.collections["addons.forces"] = {"wallForces"};
  region.collections["addons.pressurePa"] = {"pressurePa"};
  setup.values.set("regions/fluid/addons.probes/probes1/points", QJsonArray{QJsonArray{0.1, 0, 0}});
  setup.values.set("regions/fluid/addons.slice/midPlane/normal", QJsonArray{0, 0, 1});
  setup.values.set("regions/fluid/addons.forces/wallForces/patches", QJsonArray{"upperWall", "lowerWall"});
  setup.values.set("regions/fluid/numerics/fvSchemes/divSchemes/div(phi,U)", "bounded Gauss upwind");
  // The inlet by its mass flow, with k and epsilon by the conditions read only at inlets
  setup.values.set("regions/fluid/patches/inlet/U/type", "massFlowRateInletVelocity");
  setup.values.set("regions/fluid/patches/inlet/U/massFlowRate", 1e-4);
  setup.values.set("regions/fluid/patches/inlet/k/type", "uniformFixedValue");
  setup.values.set("regions/fluid/patches/inlet/epsilon/type", "turbulentInlet");
  setup.values.set("case/time/endTime", 5);
  setup.values.set("case/time/writeInterval", 5);
  return setup;
}

// pitzDaily on a transient solver, five steps of 10 µs (pisoFoam/LES/pitzDaily's step)
CaseSetup shortTransientPitzDaily() {
  CaseSetup setup = pitzDaily("kEpsilon");
  setup.values.set("case/time/deltaT", 1e-5);
  setup.values.set("case/time/endTime", 5e-5);
  setup.values.set("case/time/writeInterval", 5e-5);
  return setup;
}

CaseSetup vortexShed() { return example(QStringLiteral("vortexShed")); }

// Five of its steps, serially
CaseSetup shortVortexShed() {
  CaseSetup setup = vortexShed();
  setup.values.set("case/run/processors", 1);
  setup.values.set("case/time/endTime", 0.05);
  setup.values.set("case/time/writeInterval", 0.05);
  return setup;
}

CaseSetup shortDamBreak() {
  CaseSetup setup = damBreak();
  setup.values.set("case/time/endTime", 0.005);
  setup.values.set("case/time/writeInterval", 0.005);
  return setup;
}

} // namespace

// The example's setup is complete: pimpleFoam with Spalart-Allmaras DDES and van Driest's
// filter width, the tutorial's conditions, and its monitors, on both forks
TEST(CaseSliceTest, TheVortexSheddingExampleGeneratesTheTutorialsCase) {
  const CaseSetup setup = vortexShed();
  ASSERT_FALSE(setup.values.isEmpty());
  for (const auto &adapter : {cases::esi(), cases::foundation()}) {
    SolverRegistry registry;
    const auto solver = registry.createSolver("pimpleFoam", *adapter);
    const EffectiveCase effective = solver->interpret(setup);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(effective, builder);
    for (const Issue &issue : issues)
      EXPECT_NE(issue.severity, Issue::Severity::Error) << issue.message.toStdString();
    // The tutorial's LES settings and PIMPLE loop, which keep its Courant number near 0.5:
    // one outer corrector grew it to 4 in five steps of 0.01 s on v2606
    const QString turbulence = adapter->forkKey() == QLatin1String("esi") ? "constant/turbulenceProperties" : "constant/momentumTransport";
    EXPECT_EQ(entry(builder, turbulence, {"LES"}, "delta"), "vanDriest");
    EXPECT_EQ(entry(builder, turbulence, {"LES", "vanDriestCoeffs", "cubeRootVolCoeffs"}, "deltaCoeff"), "2");
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"ddtSchemes"}, "default"), "backward");
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,U)"), "Gauss LUST grad(U)");
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"wallDist"}, "method"), "meshWave");
    EXPECT_EQ(entry(builder, "system/fvSolution", {"PIMPLE"}, "nOuterCorrectors"), "5");
    EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "U"), "0.8");
    if (qEnvironmentVariableIsSet("STORM_DUMP_EXAMPLE")) {
      QString error;
      writeDictionaries(qEnvironmentVariable("STORM_DUMP_EXAMPLE") + "/" + adapter->forkKey(), builder, &error);
      for (const Issue &issue : issues)
        qWarning() << issue.message;
    }
  }
}

// The valve example: simpleFoam with k-omega SST, its inlet's flow rate, and the case's
// numerics, on both forks
TEST(CaseSliceTest, TheValveExampleGeneratesItsCase) {
  const CaseSetup setup = example(QStringLiteral("valve"));
  ASSERT_FALSE(setup.values.isEmpty());
  for (const auto &adapter : {cases::esi(), cases::foundation()}) {
    SolverRegistry registry;
    const auto solver = registry.createSolver("simpleFoam", *adapter);
    const EffectiveCase effective = solver->interpret(setup);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(effective, builder);
    for (const Issue &issue : issues)
      EXPECT_NE(issue.severity, Issue::Severity::Error) << issue.message.toStdString();
    if (qEnvironmentVariableIsSet("STORM_DUMP_EXAMPLE")) {
      QString error;
      writeDictionaries(qEnvironmentVariable("STORM_DUMP_EXAMPLE") + "/valve-" + adapter->forkKey(), builder, &error);
      for (const Issue &issue : issues)
        qWarning() << issue.message;
    }
  }
}

// The motorbike: simpleFoam with k-omega SST from potential flow, the tutorial's
// numerics (SIMPLEC without p relaxation) and monitors, on both forks
TEST(CaseSliceTest, TheMotorbikeExampleGeneratesTheTutorialsCase) {
  CaseSetup setup = example(QStringLiteral("motorBike"));
  ASSERT_FALSE(setup.values.isEmpty());
  for (const auto &adapter : {cases::esi(), cases::foundation()}) {
    SolverRegistry registry;
    const auto solver = registry.createSolver("simpleFoam", *adapter);
    const EffectiveCase effective = solver->interpret(setup);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(effective, builder);
    for (const Issue &issue : issues)
      EXPECT_NE(issue.severity, Issue::Severity::Error) << issue.message.toStdString();
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,U)"), "bounded Gauss linearUpwindV grad(U)");
    EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "nNonOrthogonalCorrectors"), "0");
    EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "U"), "0.9");
    const DictNode *fields = node(builder, "system/fvSolution", {"relaxationFactors", "fields"});
    EXPECT_TRUE(fields == nullptr || !fields->contains("p"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"potentialFlow"}, "nNonOrthogonalCorrectors"), "10");
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "Phi"}, "relTol"), "0.01");
    EXPECT_TRUE(builder.contains("0.orig/U"));
    EXPECT_TRUE(text(builder, "system/controlDict").contains("forceCoeffs1")) << text(builder, "system/controlDict").toStdString();
    if (qEnvironmentVariableIsSet("STORM_DUMP_EXAMPLE")) {
      QString error;
      writeDictionaries(qEnvironmentVariable("STORM_DUMP_EXAMPLE") + "/motorBike-" + adapter->forkKey(), builder, &error);
      for (const Issue &issue : issues)
        qWarning() << issue.message;
    }
  }
}

// Starting from potential flow: potentialFoam before the solver, which reads fvSolution's
// Phi (solved as p is, with the user's numerics) and potentialFlow, and writes phi as well
// as U (ESI's -writephi; Foundation's always writes it), from the inlets' conditions
// evaluated first (-initialiseUBCs: a flow rate inlet's value is 0 until then); not for a
// solver it does not fit
TEST(CaseSliceTest, PotentialFlowStartsTheIncompressibleSolvers) {
  for (const auto &adapter : {cases::esi(), cases::foundation()}) {
    SolverRegistry registry;
    CaseSetup setup = pitzDaily("kOmegaSST");
    setup.values.set("case/run/initializeFlow", true);
    setup.values.set("regions/fluid/numerics/fvSolution/solvers/p/tolerance", 1e-7);
    const auto solver = registry.createSolver("simpleFoam", *adapter);
    ASSERT_NE(solver->initSolver(), nullptr);
    const EffectiveCase effective = solver->interpret(setup);
    DictBuilder builder;
    ASSERT_FALSE(hasErrors(solver->generate(effective, builder)));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "Phi"}, "solver"), "GAMG");
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "Phi"}, "tolerance"), "1e-07");
    EXPECT_EQ(entry(builder, "system/fvSolution", {"potentialFlow"}, "nNonOrthogonalCorrectors"), "10");
    // The starting fields as written stay in 0.orig, as potentialFoam rewrites 0/U
    EXPECT_TRUE(builder.contains("0.orig/U"));
    QStringList programs;
    QStringList potentialArguments;
    for (const Command &command : solver->runSteps(effective)) {
      programs << command.program;
      if (command.program == QLatin1String("potentialFoam"))
        potentialArguments = command.arguments;
    }
    EXPECT_LT(programs.indexOf("potentialFoam"), programs.indexOf(adapter->forkKey() == "esi" ? "simpleFoam" : "foamRun"))
        << programs.join(' ').toStdString();
    const QStringList expectedArguments =
        adapter->forkKey() == "esi" ? QStringList{"-writephi", "-initialiseUBCs"} : QStringList{"-initialiseUBCs"};
    EXPECT_EQ(potentialArguments, expectedArguments);

    setup.values.set("case/run/potentialFlowCorrectors", 3);
    DictBuilder fewer;
    ASSERT_FALSE(hasErrors(solver->generate(solver->interpret(setup), fewer)));
    EXPECT_EQ(entry(fewer, "system/fvSolution", {"potentialFlow"}, "nNonOrthogonalCorrectors"), "3");

    // Off, nothing of it
    setup.values.remove("case/run/initializeFlow");
    DictBuilder off;
    ASSERT_FALSE(hasErrors(solver->generate(solver->interpret(setup), off)));
    EXPECT_EQ(node(off, "system/fvSolution", {"potentialFlow"}), nullptr);
    EXPECT_FALSE(off.contains("0.orig/U"));

    // The transient incompressible solvers fit it; VoF and buoyant ones do not
    for (const char *fits : {"icoFoam", "pisoFoam", "pimpleFoam"})
      EXPECT_NE(registry.createSolver(fits, *adapter)->initSolver(), nullptr) << fits;
    for (const char *other : {"interFoam", "multiphaseInterFoam", "buoyantSimpleFoam", "buoyantPimpleFoam"})
      EXPECT_EQ(registry.createSolver(other, *adapter)->initSolver(), nullptr) << other;
  }
}

// The scalar run started from potential flow, whose phi potentialFoam writes in 0
CaseSetup potentialScalarRun() {
  CaseSetup setup = shortScalarRun();
  setup.values.set("case/run/initializeFlow", true);
  return setup;
}

// Set STORM_TEST_BASHRC to an installed ESI OpenFOAM's etc/bashrc to run this
TEST(CaseSliceInstallTest, TheSlicesRunOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runCase(bashrc, FoamEnvironment::Variant::Esi, "simpleFoam", shortScalarRun(), "incompressible/simpleFoam/pitzDaily", "5/s");
  runCase(bashrc, FoamEnvironment::Variant::Esi, "simpleFoam", potentialScalarRun(), "incompressible/simpleFoam/pitzDaily", "0/phi");
  runCase(bashrc, FoamEnvironment::Variant::Esi, "interFoam", shortDamBreak(), "multiphase/interFoam/laminar/damBreak/damBreak",
          "0.005/alpha.water");
}

// The transient incompressible solvers: icoFoam on its cavity, pisoFoam and pimpleFoam
// on pitzDaily, each written as the fork has it
TEST(CaseSliceInstallTest, TransientIncompressibleSolversRunOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runCase(bashrc, FoamEnvironment::Variant::Esi, "icoFoam", cavity(), "incompressible/icoFoam/cavity/cavity", "0.025/U");
  runCase(bashrc, FoamEnvironment::Variant::Esi, "pisoFoam", shortTransientPitzDaily(), "incompressible/pisoFoam/LES/pitzDaily",
          "5e-05/U");
  runCase(bashrc, FoamEnvironment::Variant::Esi, "pimpleFoam", shortTransientPitzDaily(), "incompressible/pimpleFoam/RAS/pitzDaily",
          "5e-05/U");
  runCase(bashrc, FoamEnvironment::Variant::Esi, "pimpleFoam", shortVortexShed(), STORM_EXAMPLES_DIR "/vortexShed/case", "0.05/nuTilda");
}

// Set STORM_TEST_FOUNDATION_BASHRC to run this: each is foamRun's incompressibleFluid
TEST(CaseSliceInstallTest, TransientIncompressibleSolversRunOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "icoFoam", cavity(), "incompressibleFluid/cavity", "0.025/U");
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "pisoFoam", shortTransientPitzDaily(), "incompressibleFluid/pitzDailySteady",
          "5e-05/U");
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "pimpleFoam", shortTransientPitzDaily(),
          "incompressibleFluid/pitzDailySteady", "5e-05/U");
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "pimpleFoam", shortVortexShed(), STORM_EXAMPLES_DIR "/vortexShed/case",
          "0.05/nuTilda");
}

// Set STORM_TEST_FOUNDATION_BASHRC to an installed Foundation OpenFOAM (11 or later)'s
// etc/bashrc to run this
TEST(CaseSliceInstallTest, TheSlicesRunOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "simpleFoam", shortScalarRun(), "incompressibleFluid/pitzDailySteady", "5/s");
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "simpleFoam", potentialScalarRun(), "incompressibleFluid/pitzDailySteady",
          "0/phi");
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "interFoam", shortDamBreak(), "incompressibleVoF/damBreakLaminar",
          "0.005/alpha.water");
}

namespace {

// The flange example, four steps of 5 ms, on the tutorial's mesh converted from ANSYS
CaseSetup shortFlange() {
  CaseSetup setup = example(QStringLiteral("flange"));
  setup.values.set("case/time/endTime", 0.02);
  setup.values.set("case/time/writeInterval", 0.02);
  return setup;
}

// The converter's patch1 to patch4, renamed as the example renames them on import
QList<Command> flangeMesh() {
  return {{"ansysToFoam", {STORM_EXAMPLES_DIR "/flange/case/flange.ans", "-scale", "0.001"}, {}, false},
          {"sed", {"-i", "-e", "s/^\\( *\\)patch1$/\\1outerSurface/", "-e", "s/^\\( *\\)patch2$/\\1mountingFace/",
                   "-e", "s/^\\( *\\)patch3$/\\1boltSeats/", "-e", "s/^\\( *\\)patch4$/\\1bore/", "constant/polyMesh/boundary"},
           {}, false}};
}

} // namespace

// laplacianFoam on the flange: ESI's, and Foundation 12's legacy one
TEST(CaseSliceInstallTest, SolidConductionRunsOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runCase(bashrc, FoamEnvironment::Variant::Esi, "laplacianFoam", shortFlange(), {}, "0.02/T", {}, flangeMesh());
}

TEST(CaseSliceInstallTest, SolidConductionRunsOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "laplacianFoam", shortFlange(), {}, "0.02/T", {}, flangeMesh());
}

namespace {

// buoyantCavity, five steady iterations
CaseSetup shortBuoyantCavity(const QString &turbulence = QStringLiteral("kOmegaSST")) {
  CaseSetup setup = buoyantCavity(turbulence);
  setup.values.set("case/time/endTime", 5);
  setup.values.set("case/time/writeInterval", 5);
  return setup;
}

// The same with water, whose density is Boussinesq's
CaseSetup boussinesqWater(CaseSetup setup) {
  setup.values.set("regions/fluid/material", "Water");
  setup.values.set(ScopePath::moduleOption("fluid", "compressibleFlow", "equationOfState"), "Boussinesq");
  return setup;
}

// buoyantCavity with its hot wall given a heat flux and its cold one convection to the
// outside, as presets set them
CaseSetup heatedCavity() {
  SolverRegistry registry;
  const BlueprintInterpreter interpreter(registry.catalog());
  CaseSetup setup = shortBuoyantCavity();
  const SolverDefinition *definition = registry.definition("buoyantSimpleFoam");
  interpreter.applyPreset(*definition, setup, "fluid", "hot", "heatFluxWall", {{"q", 200}});
  interpreter.applyPreset(*definition, setup, "fluid", "cold", "convectiveWall", {{"h", 25}, {"Ta", 288.15}});
  return setup;
}

void runBuoyantCases(const QString &bashrc, FoamEnvironment::Variant variant) {
  const bool esi = variant == FoamEnvironment::Variant::Esi;
  const QString cavityTutorial = esi ? "heatTransfer/buoyantSimpleFoam/buoyantCavity" : "fluid/buoyantCavity";
  const QString roomTutorial = esi ? "heatTransfer/buoyantPimpleFoam/hotRoom" : "fluid/hotRoom";
  runCase(bashrc, variant, "buoyantSimpleFoam", shortBuoyantCavity(), cavityTutorial, "5/T");
  runCase(bashrc, variant, "buoyantSimpleFoam", shortBuoyantCavity("laminar"), cavityTutorial, "5/T");
  runCase(bashrc, variant, "buoyantSimpleFoam", boussinesqWater(shortBuoyantCavity("laminar")), cavityTutorial, "5/T");
  runCase(bashrc, variant, "buoyantSimpleFoam", heatedCavity(), cavityTutorial, "5/T");
  runCase(bashrc, variant, "buoyantPimpleFoam", hotRoom(), roomTutorial, "4/T");
  runCase(bashrc, variant, "buoyantPimpleFoam", boussinesqWater(hotRoom("laminar")), roomTutorial, "4/T");
}

} // namespace

// The buoyant solvers on their tutorials' meshes: buoyantSimpleFoam with k-ω SST, laminar,
// and Boussinesq water on buoyantCavity, and buoyantPimpleFoam with k-ε and Boussinesq
// water on hotRoom
TEST(CaseSliceInstallTest, BuoyantSolversRunOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runBuoyantCases(bashrc, FoamEnvironment::Variant::Esi);
}

// Set STORM_TEST_FOUNDATION_BASHRC to run this: each is foamRun's fluid module
TEST(CaseSliceInstallTest, BuoyantSolversRunOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runBuoyantCases(bashrc, FoamEnvironment::Variant::Foundation);
}

namespace {

QStringList errorsOf(const QList<Issue> &issues) {
  QStringList errors;
  for (const Issue &issue : issues) {
    if (issue.severity == Issue::Severity::Error)
      errors << issue.message;
  }
  return errors;
}

bool hasMessage(const QList<Issue> &issues, Issue::Severity severity, const QString &part) {
  return std::any_of(issues.cbegin(), issues.cend(),
                     [&](const Issue &issue) { return issue.severity == severity && issue.message.contains(part); });
}

} // namespace

// buoyantSimpleFoam's files on each fork, as buoyantCavity has them: the thermophysical
// properties (thermophysicalProperties with Hf, physicalProperties with hf), p computed
// from an absolute p_rgh, T solved as h, and buoyantCavity's SIMPLE without SIMPLEC
TEST(CaseSliceTest, BuoyantSimpleFoamWritesTheTutorialsThermophysicsOnBothForks) {
  SolverRegistry registry;
  for (const auto &adapter : {esi(), foundation()}) {
    const bool onEsi = adapter->forkKey() == QLatin1String("esi");
    SCOPED_TRACE(adapter->forkKey().toStdString());
    const auto solver = registry.createSolver("buoyantSimpleFoam", *adapter);
    const EffectiveCase effective = solver->interpret(buoyantCavity());
    EXPECT_EQ(sorted(effective.regions.first().fieldNames()), sorted({"U", "p", "p_rgh", "T", "alphat", "k", "omega", "nut"}));
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(effective, builder);
    ASSERT_FALSE(hasErrors(issues)) << errorsOf(issues).join('\n').toStdString();

    const QString thermo = onEsi ? "constant/thermophysicalProperties" : "constant/physicalProperties";
    EXPECT_EQ(entry(builder, thermo, {"thermoType"}, "type"), QStringLiteral("heRhoThermo"));
    EXPECT_EQ(entry(builder, thermo, {"thermoType"}, "thermo"), QStringLiteral("hConst"));
    EXPECT_EQ(entry(builder, thermo, {"thermoType"}, "equationOfState"), QStringLiteral("perfectGas"));
    EXPECT_EQ(entry(builder, thermo, {"thermoType"}, "energy"), QStringLiteral("sensibleEnthalpy"));
    EXPECT_EQ(entry(builder, thermo, {"mixture", "specie"}, "molWeight"), QStringLiteral("28.96"));
    EXPECT_EQ(entry(builder, thermo, {"mixture", "thermodynamics"}, "Cp"), QStringLiteral("1004.4"));
    EXPECT_EQ(entry(builder, thermo, {"mixture", "thermodynamics"}, onEsi ? "Hf" : "hf"), QStringLiteral("0"));
    EXPECT_EQ(entry(builder, thermo, {"mixture", "transport"}, "mu"), QStringLiteral("1.831e-05"));
    EXPECT_EQ(entry(builder, thermo, {"mixture", "transport"}, "Pr"), QStringLiteral("0.705"));
    // No density's coefficients for a perfect gas, and no viscosity model of an
    // incompressible fluid in Foundation's shared physicalProperties
    EXPECT_EQ(node(builder, thermo, {"mixture", "equationOfState"}), nullptr);
    EXPECT_FALSE(node(builder, thermo, {})->contains("viscosityModel"));
    EXPECT_FALSE(builder.contains("constant/transportProperties"));
    // p_rgh is absolute in both: no pRef
    EXPECT_FALSE(builder.contains("constant/pRef"));
    EXPECT_EQ(entry(builder, "constant/g", {}, "value"), QStringLiteral("(0 -9.81 0)"));
    const QString turbulence = onEsi ? "constant/turbulenceProperties" : "constant/momentumTransport";
    EXPECT_EQ(entry(builder, turbulence, {"RAS"}, onEsi ? "RASModel" : "model"), QStringLiteral("kOmegaSST"));

    // p is computed from p_rgh everywhere; p_rgh starts from p's absolute value
    EXPECT_EQ(entry(builder, "0/p", {}, "internalField"), QStringLiteral("uniform 100000"));
    EXPECT_EQ(entry(builder, "0/p", {"boundaryField", "hot"}, "type"), QStringLiteral("calculated"));
    EXPECT_EQ(entry(builder, "0/p_rgh", {}, "internalField"), QStringLiteral("uniform 100000"));
    EXPECT_EQ(entry(builder, "0/p_rgh", {"boundaryField", "topAndBottom"}, "type"), QStringLiteral("fixedFluxPressure"));
    EXPECT_EQ(entry(builder, "0/T", {}, "internalField"), QStringLiteral("uniform 293"));
    EXPECT_EQ(entry(builder, "0/T", {"boundaryField", "hot"}, "value"), QStringLiteral("uniform 307.75"));
    EXPECT_EQ(entry(builder, "0/T", {"boundaryField", "frontAndBack"}, "type"), QStringLiteral("zeroGradient"));
    EXPECT_EQ(entry(builder, "0/alphat", {"boundaryField", "cold"}, "type"), QStringLiteral("compressible::alphatWallFunction"));
    EXPECT_EQ(entry(builder, "0/nut", {"boundaryField", "cold"}, "type"), QStringLiteral("nutkWallFunction"));

    // Steady: buoyantCavity's SIMPLE and factors, h for T, and the level of p at a cell
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"ddtSchemes"}, "default"), QStringLiteral("steadyState"));
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,h)"), QStringLiteral("bounded Gauss upwind"));
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,K)"), QStringLiteral("bounded Gauss upwind"));
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(((rho*nuEff)*dev2(T(grad(U)))))"), QStringLiteral("Gauss linear"));
    const DictNode *simple = node(builder, "system/fvSolution", {"SIMPLE"});
    ASSERT_NE(simple, nullptr);
    EXPECT_FALSE(simple->contains("consistent"));
    EXPECT_EQ(simple->value("momentumPredictor"), QStringLiteral("no"));
    EXPECT_EQ(simple->value("pRefCell"), QStringLiteral("0"));
    EXPECT_EQ(simple->value("pRefValue"), QStringLiteral("100000"));
    const DictNode *residuals = simple->child("residualControl");
    EXPECT_EQ(sorted(residuals->keys()), sorted({"p_rgh", "U", "h", "k", "omega"}));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "fields"}, "rho"), QStringLiteral("1"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "fields"}, "p_rgh"), QStringLiteral("0.7"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "U"), QStringLiteral("0.3"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "h"), QStringLiteral("0.3"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "k"), QStringLiteral("0.7"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "p_rgh"}, "solver"), QStringLiteral("GAMG"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "h"}, "solver"), QStringLiteral("PBiCGStab"));
    for (const char *absent : {"p", "T", "\"rho.*\""})
      EXPECT_EQ(node(builder, "system/fvSolution", {"solvers", absent}), nullptr) << absent;

    EXPECT_EQ(entry(builder, "system/controlDict", {}, onEsi ? "application" : "solver"),
              onEsi ? QStringLiteral("buoyantSimpleFoam") : QStringLiteral("fluid"));
    // The residuals by the equations solved
    EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "residuals"}, "fields"), QStringLiteral("(U h p_rgh k omega)"));
  }
}

// buoyantPimpleFoam as hotRoom has it in both forks: PIMPLE with a momentum predictor,
// the continuity equation's solver, Final solvers, and a time step by the Courant number
TEST(CaseSliceTest, BuoyantPimpleFoamIsTransientWithAnAdjustableStep) {
  SolverRegistry registry;
  EXPECT_TRUE(registry.definition("buoyantPimpleFoam")->adjustableTimeStep());
  for (const auto &adapter : {esi(), foundation()}) {
    SCOPED_TRACE(adapter->forkKey().toStdString());
    const auto solver = registry.createSolver("buoyantPimpleFoam", *adapter);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(solver->interpret(hotRoom()), builder);
    ASSERT_FALSE(hasErrors(issues)) << errorsOf(issues).join('\n').toStdString();
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"ddtSchemes"}, "default"), QStringLiteral("Euler"));
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "default"), QStringLiteral("none"));
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,K)"), QStringLiteral("Gauss linear"));
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,h)"), QStringLiteral("Gauss upwind"));
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,epsilon)"), QStringLiteral("Gauss limitedLinear 1"));
    const DictNode *pimple = node(builder, "system/fvSolution", {"PIMPLE"});
    ASSERT_NE(pimple, nullptr);
    EXPECT_EQ(pimple->value("momentumPredictor"), QStringLiteral("yes"));
    EXPECT_EQ(pimple->value("nOuterCorrectors"), QStringLiteral("1"));
    EXPECT_EQ(pimple->value("nCorrectors"), QStringLiteral("2"));
    EXPECT_EQ(pimple->value("pRefValue"), QStringLiteral("100000"));
    EXPECT_EQ(node(builder, "system/fvSolution", {"SIMPLE"}), nullptr);
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "\"rho.*\""}, "solver"), QStringLiteral("PCG"));
    EXPECT_EQ(node(builder, "system/fvSolution", {"solvers", "\"rho.*\"Final"}), nullptr);
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "p_rghFinal"}, "relTol"), QStringLiteral("0"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "hFinal"}, "relTol"), QStringLiteral("0"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "h"), QStringLiteral("1"));
    EXPECT_EQ(node(builder, "system/fvSolution", {"relaxationFactors", "fields"}), nullptr);
    EXPECT_EQ(entry(builder, "system/controlDict", {}, "adjustTimeStep"), QStringLiteral("yes"));
    EXPECT_EQ(entry(builder, "system/controlDict", {}, "maxCo"), QStringLiteral("1"));
    EXPECT_EQ(entry(builder, "system/controlDict", {}, "writeControl"), QStringLiteral("adjustableRunTime"));
    EXPECT_EQ(entry(builder, "system/controlDict", {}, "deltaT"), QStringLiteral("1"));
  }
}

// A Boussinesq density writes its coefficients, and the material's properties a perfect
// gas does not read are its alone
TEST(CaseSliceTest, ABoussinesqFluidWritesItsReferenceDensity) {
  SolverRegistry registry;
  CaseSetup setup = buoyantCavity("laminar");
  setup.values.set("regions/fluid/material", "Water");
  setup.values.set(ScopePath::moduleOption("fluid", "compressibleFlow", "equationOfState"), "Boussinesq");
  for (const auto &adapter : {esi(), foundation()}) {
    SCOPED_TRACE(adapter->forkKey().toStdString());
    const auto solver = registry.createSolver("buoyantSimpleFoam", *adapter);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(solver->interpret(setup), builder);
    ASSERT_FALSE(hasErrors(issues)) << errorsOf(issues).join('\n').toStdString();
    const QString thermo = adapter->name(ForkName::ThermophysicalPropertiesDict);
    EXPECT_EQ(entry(builder, thermo, {"thermoType"}, "equationOfState"), QStringLiteral("Boussinesq"));
    EXPECT_EQ(entry(builder, thermo, {"mixture", "equationOfState"}, "rho0"), QStringLiteral("998.2"));
    EXPECT_EQ(entry(builder, thermo, {"mixture", "equationOfState"}, "T0"), QStringLiteral("293.15"));
    EXPECT_EQ(entry(builder, thermo, {"mixture", "equationOfState"}, "beta"), QStringLiteral("0.000207"));
    // Laminar: no alphat or turbulence fields
    EXPECT_FALSE(builder.contains("0/alphat"));
    EXPECT_EQ(entry(builder, adapter->name(ForkName::MomentumTransportDict), {}, "simulationType"), QStringLiteral("laminar"));
  }
}

// What the case cannot be written with: a liquid as a perfect gas, a property the density
// needs, and absolute temperatures and pressures at or below 0. Nothing is written then.
TEST(CaseSliceTest, BuoyantCasesThatCannotRunAreRefused) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto solver = registry.createSolver("buoyantSimpleFoam", *adapter);
  const auto refused = [&](const CaseSetup &setup, const QString &part) {
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(solver->interpret(setup), builder);
    EXPECT_TRUE(hasMessage(issues, Issue::Severity::Error, part)) << errorsOf(issues).join('\n').toStdString();
    EXPECT_TRUE(builder.isEmpty());
  };

  CaseSetup water = buoyantCavity();
  water.values.set("regions/fluid/material", "Water");
  refused(water, "Water is not a gas");

  CaseSetup custom = buoyantCavity();
  custom.materials.append({"Oil", "thermoFluid", QJsonObject{{"molWeight", 300}, {"Cp", 2000}, {"mu", 0.01}, {"Pr", 100}, {"Hf", 0}}});
  custom.values.set("regions/fluid/material", "Oil");
  custom.values.set(ScopePath::moduleOption("fluid", "compressibleFlow", "equationOfState"), "Boussinesq");
  refused(custom, "has no rho0");

  CaseSetup noViscosity = buoyantCavity();
  noViscosity.materials.append({"Thin", "thermoFluid",
                                QJsonObject{{"molWeight", 28.96}, {"Cp", 1004.4}, {"mu", 0}, {"Pr", 0.705}, {"Hf", 0}}});
  noViscosity.values.set("regions/fluid/material", "Thin");
  refused(noViscosity, "mu must be above 0");

  CaseSetup coldStart = buoyantCavity();
  coldStart.values.set("regions/fluid/initialFields/T", 0);
  refused(coldStart, "temperature (T) must be above 0 K");

  CaseSetup coldWall = buoyantCavity();
  coldWall.values.set("regions/fluid/patches/cold/T/value", -10);
  refused(coldWall, "T on cold: Value must be above 0 K");

  CaseSetup vacuum = buoyantCavity();
  vacuum.values.set("regions/fluid/initialFields/p", 0);
  refused(vacuum, "absolute pressure (p) must be above 0 Pa");

  // An outlet at a gauge pressure of 0 is a vacuum when p_rgh is absolute
  CaseSetup gauge = buoyantCavity();
  setRole(gauge, "fluid", "topAndBottom", "outlet");
  gauge.values.set("regions/fluid/patches/topAndBottom/p_rgh/p", 0);
  refused(gauge, "p_rgh on topAndBottom: Pressure must be above 0 Pa");

  // Warnings only: a Boussinesq density over a wide range, and no gravity
  CaseSetup wide = buoyantCavity("laminar");
  wide.values.set(ScopePath::moduleOption("fluid", "compressibleFlow", "equationOfState"), "Boussinesq");
  wide.values.set("regions/fluid/patches/hot/T/value", 400);
  wide.values.set(ScopePath::moduleOption("fluid", "gravity", "g"), QJsonArray{0, 0, 0});
  DictBuilder builder;
  const QList<Issue> issues = solver->generate(solver->interpret(wide), builder);
  EXPECT_FALSE(hasErrors(issues)) << errorsOf(issues).join('\n').toStdString();
  EXPECT_TRUE(hasMessage(issues, Issue::Severity::Warning, "Boussinesq density changes by"));
  EXPECT_TRUE(hasMessage(issues, Issue::Severity::Warning, "Gravity is zero"));
}

// A buoyant solver's pressure conditions: p is computed on every patch, p_rgh takes only
// the conditions of an absolute p_rgh, and the presets give absolute pressures
TEST(CaseSliceTest, BuoyantPatchesTakeOnlyConditionsTheSolverCanUse) {
  SolverRegistry registry;
  const SolverDefinition *definition = registry.definition("buoyantSimpleFoam");
  const BlueprintInterpreter interpreter(registry.catalog());
  CaseSetup setup = buoyantCavity();
  setRole(setup, "fluid", "hot", "inlet");
  setRole(setup, "fluid", "cold", "outlet");
  const EffectiveCase effective = interpreter.interpret(*definition, setup);
  const EffectiveRegion &region = effective.regions.first();
  for (const EffectivePatch &patch : region.patches) {
    SCOPED_TRACE(patch.name.toStdString());
    EXPECT_EQ(patch.bcs.value("p").allowed, QStringList{"calculated"});
    EXPECT_FALSE(patch.bcs.value("p_rgh").allowed.contains("fixedValue"));
    EXPECT_FALSE(patch.bcs.value("p_rgh").allowed.contains("totalPressure"));
  }
  EXPECT_EQ(region.patches[3].bcs.value("p_rgh").type, QStringLiteral("prghPressure"));
  EXPECT_EQ(region.patches[3].bcs.value("p_rgh").params.value("p").toDouble(), 100000);

  // Each preset leaves p to its role, gives p_rgh an absolute pressure, and T its role's
  EXPECT_EQ(interpreter.presetInputDefaults("pressureOutlet", &region).value("pressure").toDouble(), 100000);
  for (const char *preset : {"velocityInlet", "massFlowInlet", "pressureInlet", "pressureOutlet", "opening", "wall"}) {
    SCOPED_TRACE(preset);
    CaseSetup applied = setup;
    ASSERT_FALSE(hasErrors(interpreter.applyPreset(*definition, applied, "fluid", "hot", preset)));
    const EffectiveCase after = interpreter.interpret(*definition, applied);
    ASSERT_FALSE(hasErrors(after.issues)) << errorsOf(after.issues).join('\n').toStdString();
    const EffectivePatch &hot = after.regions.first().patches[2];
    for (const QString &field : hot.bcs.keys())
      EXPECT_TRUE(hot.bcs.value(field).allowed.isEmpty() || hot.bcs.value(field).allowed.contains(hot.bcs.value(field).type))
          << field.toStdString() << " " << hot.bcs.value(field).type.toStdString();
    EXPECT_EQ(hot.bcs.value("p").type, QStringLiteral("calculated"));
    EXPECT_FALSE(applied.values.contains("regions/fluid/patches/hot/p/type"));
    const QJsonObject p_rgh = hot.bcs.value("p_rgh").params;
    for (const char *key : {"p", "p0"}) {
      if (p_rgh.contains(key))
        EXPECT_EQ(p_rgh.value(key).toDouble(), 100000) << key;
    }
  }
  // An incompressible solver's presets keep their gauge pressure
  const SolverDefinition *simple = registry.definition("simpleFoam");
  const EffectiveCase incompressible = interpreter.interpret(*simple, pitzDaily("kEpsilon"));
  EXPECT_EQ(interpreter.presetInputDefaults("pressureOutlet", &incompressible.regions.first()).value("pressure").toDouble(), 0);
}

// A wall's heat flux, power, or convection to the outside: ESI's
// externalWallHeatFluxTemperature with its mode and κ from the region's thermo, Foundation's
// externalTemperature; offered for a fluid's and a CHT solid's T, not laplacianFoam's,
// whose T has no κ to give them
TEST(CaseSliceTest, WallsTakeAHeatFluxAPowerOrConvection) {
  SolverRegistry registry;
  const BlueprintInterpreter interpreter(registry.catalog());
  const SolverDefinition *buoyant = registry.definition("buoyantSimpleFoam");
  CaseSetup setup = buoyantCavity();
  ASSERT_FALSE(hasErrors(interpreter.applyPreset(*buoyant, setup, "fluid", "hot", "heatFluxWall", {{"q", 250}})));
  ASSERT_FALSE(hasErrors(interpreter.applyPreset(*buoyant, setup, "fluid", "cold", "convectiveWall", {{"h", 5}, {"Ta", 298.15}})));
  ASSERT_FALSE(hasErrors(interpreter.applyPreset(*buoyant, setup, "fluid", "topAndBottom", "heatPowerWall", {{"Q", 12}})));
  const auto check = [&](const IForkAdapter &adapter, bool esi) {
    const auto solver = registry.createSolver("buoyantSimpleFoam", adapter);
    const EffectiveCase effective = solver->interpret(setup);
    DictBuilder written;
    const QList<Issue> issues = solver->generate(effective, written);
    ASSERT_TRUE(errorsOf(issues).isEmpty()) << errorsOf(issues).join('\n').toStdString();
    const QStringList hot{"boundaryField", "hot"}, cold{"boundaryField", "cold"}, sides{"boundaryField", "topAndBottom"};
    EXPECT_EQ(entry(written, "0/U", hot, "type"), "noSlip");
    EXPECT_EQ(entry(written, "0/T", hot, "q"), "250");
    EXPECT_EQ(entry(written, "0/T", hot, "value"), "uniform 293");
    EXPECT_EQ(entry(written, "0/T", cold, "h"), "5");
    EXPECT_EQ(entry(written, "0/T", cold, "Ta"), "298.15");
    EXPECT_EQ(entry(written, "0/T", sides, "Q"), "12");
    if (esi) {
      for (const QStringList &patch : {hot, cold, sides}) {
        EXPECT_EQ(entry(written, "0/T", patch, "type"), "externalWallHeatFluxTemperature");
        EXPECT_EQ(entry(written, "0/T", patch, "kappaMethod"), "fluidThermo");
      }
      EXPECT_EQ(entry(written, "0/T", hot, "mode"), "flux");
      EXPECT_EQ(entry(written, "0/T", cold, "mode"), "coefficient");
      EXPECT_EQ(entry(written, "0/T", sides, "mode"), "power");
    } else {
      for (const QStringList &patch : {hot, cold, sides}) {
        EXPECT_EQ(entry(written, "0/T", patch, "type"), "externalTemperature");
        EXPECT_TRUE(entry(written, "0/T", patch, "mode").isEmpty());
        EXPECT_TRUE(entry(written, "0/T", patch, "kappaMethod").isEmpty());
      }
    }
  };
  const auto onEsi = esi();
  const auto onFoundation = foundation();
  check(*onEsi, true);
  check(*onFoundation, false);

  // A CHT solid's wall, κ from the solid's thermo
  const SolverDefinition *cht = registry.definition("chtMultiRegionSimpleFoam");
  CaseSetup pipe = heatedPipe();
  const EffectiveCase before = interpreter.interpret(*cht, pipe);
  EXPECT_TRUE(interpreter.presetFits("convectiveWall", before.region("solid")));
  EXPECT_FALSE(interpreter.presetFits("velocityInlet", before.region("solid")));
  ASSERT_FALSE(hasErrors(interpreter.applyPreset(*cht, pipe, "solid", "outerWall", "heatFluxWall", {{"q", 5000}})));
  const auto chtSolver = registry.createSolver("chtMultiRegionSimpleFoam", *onEsi);
  DictBuilder chtWritten;
  const QList<Issue> chtIssues = chtSolver->generate(chtSolver->interpret(pipe), chtWritten);
  ASSERT_TRUE(errorsOf(chtIssues).isEmpty()) << errorsOf(chtIssues).join('\n').toStdString();
  EXPECT_EQ(entry(chtWritten, "0/solid/T", {"boundaryField", "outerWall"}, "type"), "externalWallHeatFluxTemperature");
  EXPECT_EQ(entry(chtWritten, "0/solid/T", {"boundaryField", "outerWall"}, "kappaMethod"), "solidThermo");
  EXPECT_EQ(entry(chtWritten, "0/solid/T", {"boundaryField", "outerWall"}, "q"), "5000");

  // laplacianFoam's T has no κ: not offered, and refused
  const SolverDefinition *laplacian = registry.definition("laplacianFoam");
  CaseSetup flange = example("flange");
  const EffectiveCase conduction = interpreter.interpret(*laplacian, flange);
  for (const char *preset : {"heatFluxWall", "heatPowerWall", "convectiveWall"})
    EXPECT_FALSE(interpreter.presetFits(preset, &conduction.regions.first())) << preset;
  EXPECT_TRUE(interpreter.presetFits("fixedTemperature", &conduction.regions.first()));
  EXPECT_TRUE(hasErrors(interpreter.applyPreset(*laplacian, flange, conduction.regions.first().name,
                                                conduction.regions.first().patches.first().name, "heatFluxWall", {})));
  EXPECT_FALSE(conduction.regions.first().patches.first().bcs.value("T").allowed.contains("externalWallHeatFlux"));
  // and the fluid presets are a fluid's alone
  EXPECT_FALSE(interpreter.presetFits("fixedTemperature", &before.regions.first()));
}

// The starting temperature and absolute pressure are set; p_rgh starts from p, and the
// reference cell holds p's level unless the operating conditions say otherwise
TEST(CaseSliceTest, BuoyantInitialConditionsStartFromTheAbsolutePressure) {
  SolverRegistry registry;
  const auto adapter = foundation();
  const auto solver = registry.createSolver("buoyantPimpleFoam", *adapter);
  CaseSetup setup = hotRoom();
  setup.values.set("regions/fluid/initialFields/p", 101325);
  setup.values.set("regions/fluid/initialFields/T", 295);
  setup.values.set("regions/fluid/initialFields/p_rgh", 5);
  const EffectiveCase effective = solver->interpret(setup);
  EXPECT_FALSE(effective.applies("regions/fluid/initialFields/p_rgh"));
  EXPECT_TRUE(effective.applies("regions/fluid/initialFields/p"));
  EXPECT_EQ(registry.definition("buoyantPimpleFoam")->blueprint.initializationFields,
            (QStringList{"U", "p", "T", "k", "epsilon", "omega"}));
  DictBuilder builder;
  ASSERT_FALSE(hasErrors(solver->generate(effective, builder)));
  EXPECT_EQ(entry(builder, "0/p", {}, "internalField"), QStringLiteral("uniform 101325"));
  EXPECT_EQ(entry(builder, "0/p_rgh", {}, "internalField"), QStringLiteral("uniform 101325"));
  EXPECT_EQ(entry(builder, "0/T", {}, "internalField"), QStringLiteral("uniform 295"));
  EXPECT_EQ(entry(builder, "0/T", {"boundaryField", "floor"}, "value"), QStringLiteral("uniform 310"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"PIMPLE"}, "pRefValue"), QStringLiteral("101325"));

  setup.values.set("regions/fluid/operating/pRefValue", 2e5);
  DictBuilder operating;
  ASSERT_FALSE(hasErrors(solver->generate(solver->interpret(setup), operating)));
  EXPECT_EQ(entry(operating, "system/fvSolution", {"PIMPLE"}, "pRefValue"), QStringLiteral("200000"));
}

namespace {

// damBreak with water placed by each kind of selector: a sphere, a cylinder along z, and
// the inside of a closed STL of the project, which this writes into its geometry/
CaseSetup damBreakShapes(const QString &projectDirectory) {
  CaseSetup setup = shortDamBreak();
  QDir(projectDirectory).mkpath("geometry");
  writeBoxStl(QDir(projectDirectory).filePath("geometry/tank.stl"), {0.35, 0.1, -1}, {0.5, 0.25, 1});
  RegionScope &region = setup.tree.regions.first();
  const QString base = ScopePath::item("fluid", "initialization", "");
  const auto add = [&](const QString &item, const QJsonObject &selector) {
    region.collections["initialization"] << item;
    setup.values.set(base + item + "/selector", selector);
    setup.values.set(base + item + "/values/alpha.water", 1);
  };
  add("drop", QJsonObject{{"type", "sphere"}, {"centre", QJsonArray{0.45, 0.45, 0.007}}, {"radius", 0.05}});
  add("jet", QJsonObject{{"type", "cylinder"}, {"p1", QJsonArray{0.2, 0.45, -1}}, {"p2", QJsonArray{0.2, 0.45, 1}}, {"radius", 0.04}});
  add("tank", QJsonObject{{"type", "surface"}, {"geometry", "tank"}, {"side", "inside"}, {"outsidePoint", QJsonArray{0.05, 0.5, 0.007}}});
  // The same STL at half its size, moved into air (x 0.2525 to 0.3275, y 0.2925 to 0.3675),
  // which the case reads as a moved copy of its own
  add("movedTank", QJsonObject{{"type", "surface"}, {"geometry", "tank"}, {"side", "inside"}, {"outsidePoint", QJsonArray{0.05, 0.5, 0.007}},
                               {"translate", QJsonArray{-0.135, 0.155, 0}}, {"scale", 0.5}});
  return setup;
}

CaseSetup shortDamBreak4phase() {
  CaseSetup setup = damBreak4phase();
  // A contact angle on the floor, every phase's (multiphaseContactAngle)
  for (const char *phase : {"water", "oil", "mercury", "air"}) {
    setup.values.set(QStringLiteral("regions/fluid/patches/lowerWall/alpha.") + phase + "/type", "multiphaseContactAngle");
    setup.values.set(QStringLiteral("regions/fluid/patches/lowerWall/alpha.") + phase + "/theta0", 70);
  }
  setup.values.set("case/time/endTime", 0.005);
  setup.values.set("case/time/writeInterval", 0.005);
  return setup;
}

// damBreak4phase's tank made 3-D (0.058 m deep, 4 cells, its front and back walls), as
// refinement splits a cell in all three directions, with its mesh refined at the water's
// interfaces as it runs: a few steps, written at the end with the cells refined
void runRefinedMultiphase(const QString &bashrc, FoamEnvironment::Variant variant) {
  const bool esi = variant == FoamEnvironment::Variant::Esi;
  FoamEnvironment environment(bashrc);
  ASSERT_TRUE(environment.found());
  const QString tutorial = QDir(environment.root()).filePath(
      esi ? "tutorials/multiphase/multiphaseInterFoam/laminar/damBreak4phase" : "tutorials/incompressibleMultiphaseVoF/damBreak4phaseLaminar");
  QTemporaryDir copy;
  ASSERT_TRUE(QDir().mkpath(copy.filePath("system")));
  QString block = readFile(tutorial + "/system/blockMeshDict");
  ASSERT_FALSE(block.isEmpty());
  block.replace(QRegularExpression(" 0\\.1\\)"), " 0.4)");
  block.replace(QRegularExpression("(\\(\\d+ \\d+) 1\\)"), "\\1 4)");
  {
    QFile file(copy.filePath("system/blockMeshDict"));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(block.toUtf8());
  }
  CaseSetup setup = damBreak4phase();
  const QString name = setup.tree.regions.first().name;
  setRole(setup, name, QStringLiteral("defaultFaces"), QStringLiteral("wall"));
  setup.values.set(QStringLiteral("regions/") + name + "/modules/vof/refineInterface", true);
  setup.values.set(QStringLiteral("regions/") + name + "/modules/vof/maxRefinement", 1);
  setup.values.set(QStringLiteral("regions/") + name + "/modules/vof/maxCells", 200000);
  setup.values.set("case/time/deltaT", 0.0005);
  setup.values.set("case/time/endTime", 0.003);
  setup.values.set("case/time/writeInterval", 0.003);
  // A mesh of its own at the end: refined where water meets the others
  runCase(bashrc, variant, "multiphaseInterFoam", setup, copy.path(), "0.003/polyMesh/owner");
}

void runVoFCases(const QString &bashrc, FoamEnvironment::Variant variant) {
  const bool esi = variant == FoamEnvironment::Variant::Esi;
  QTemporaryDir project;
  runCase(bashrc, variant, "interFoam", damBreakShapes(project.path()),
          esi ? "multiphase/interFoam/laminar/damBreak/damBreak" : "incompressibleVoF/damBreakLaminar", "0.005/alpha.water",
          project.path());
  runCase(bashrc, variant, "multiphaseInterFoam", shortDamBreak4phase(),
          esi ? "multiphase/multiphaseInterFoam/laminar/damBreak4phase" : "incompressibleMultiphaseVoF/damBreak4phaseLaminar",
          "0.005/alpha.mercury");
  // Under RANS: k-epsilon, as Foundation 12's damBreak4phase, and k-omega SST, with the
  // wall functions of their walls
  for (const char *model : {"kEpsilon", "kOmegaSST"}) {
    SCOPED_TRACE(model);
    CaseSetup turbulent = shortDamBreak4phase();
    turbulent.values.set("regions/fluid/modules/turbulence/model", QLatin1String(model));
    runCase(bashrc, variant, "multiphaseInterFoam", turbulent,
            esi ? "multiphase/multiphaseInterFoam/laminar/damBreak4phase" : "incompressibleMultiphaseVoF/damBreak4phaseLaminar",
            "0.005/nut");
  }
  // interFoam with a contact angle on the floor (constantAlphaContactAngle) and a passive
  // scalar carried by the mixture's flux: both run, and the scalar is written
  CaseSetup wetting = damBreakShapes(project.path());
  wetting.values.set("regions/fluid/patches/lowerWall/alpha.water/type", "constantAlphaContactAngle");
  wetting.values.set("regions/fluid/patches/lowerWall/alpha.water/theta0", 70);
  wetting.tree.regions.first().collections["addons.passiveScalar"] = {"dye"};
  runCase(bashrc, variant, "interFoam", wetting, esi ? "multiphase/interFoam/laminar/damBreak/damBreak" : "incompressibleVoF/damBreakLaminar",
          "0.005/dye", project.path(), {}, [esi](const QDir &dir) {
            EXPECT_TRUE(readFile(dir.filePath("0.orig/alpha.water")).contains(esi ? "constantAlphaContactAngle;" : "contactAngle;"));
          });
  if (!esi)
    return;
  // A phase of its own viscosity model (ESI's VoF only): the solver reads each, as its
  // log says, and runs
  const auto selects = [](const QStringList &models) {
    return [models](const QDir &dir) {
      QString log;
      for (const QString &name : QDir(dir.filePath("logs")).entryList({"*Foam-*.log"}))
        log += QString::fromUtf8(readFile(dir.filePath("logs/" + name)));
      for (const QString &model : models)
        EXPECT_TRUE(log.contains("Selecting incompressible transport model " + model)) << model.toStdString();
    };
  };
  CaseSetup carreau = damBreakShapes(project.path());
  carreau.materials.append({"Syrup", "incompressibleFluid",
                            QJsonObject{{"nu", 1e-3}, {"rho", 1300}, {"eta0", 5}, {"etaInf", 0.01}, {"lambda", 0.5}, {"n", 0.5}}});
  carreau.values.set("regions/fluid/phases/water/material", "Syrup");
  carreau.values.set("regions/fluid/phases/water/viscosity", "BirdCarreau");
  runCase(bashrc, variant, "interFoam", carreau, "multiphase/interFoam/laminar/damBreak/damBreak", "0.005/alpha.water", project.path(),
          {}, selects({"BirdCarreau", "Newtonian"}));
  CaseSetup melt = shortDamBreak4phase();
  melt.materials.append({"Melt", "incompressibleFluid",
                         QJsonObject{{"nu", 1e-3}, {"rho", 500}, {"K", 10}, {"n", 0.4}, {"etaMin", 0.01}, {"etaMax", 100}}});
  melt.values.set("regions/fluid/phases/oil/material", "Melt");
  melt.values.set("regions/fluid/phases/oil/viscosity", "powerLaw");
  runCase(bashrc, variant, "multiphaseInterFoam", melt, "multiphase/multiphaseInterFoam/laminar/damBreak4phase", "0.005/alpha.mercury", {},
          {}, selects({"powerLaw", "Newtonian"}));
}

} // namespace

namespace {

// The blockMesh volume-of-fluid examples, a few steps each on their own meshes: setFields
// by a box, a tilted level, a sphere, and a level with a drop given its own velocity; the
// first step's phase volume is the one the shapes hold, to within a row of cells
void runVoFExamples(const QString &bashrc, FoamEnvironment::Variant variant) {
  const struct {
    const char *name;
    double end;
    double volume;
    // Of the volume: the cells along a shape's edge are wholly in or out
    double tolerance;
  } examples[] = {
      // A box of 0.1461 x 0.292 m², 0.0146 m deep, on cells of 13 mm: 3.7% over (v2606, 12)
      {"damBreak", 0.005, 0.1461 * 0.292 * 0.0146, 0.06},
      // 0.25 m deep across 1 m, tilted about the middle, 0.01 m deep
      {"sloshingTank", 0.005, 0.25 * 1 * 0.01, 0.03},
      // The liquid: 1 x 2 m less a circle of 0.25 m, 0.0125 m deep
      {"risingBubble", 0.005, (2 - M_PI * 0.0625) * 0.0125, 0.03},
      // The pool, 40 x 10 mm, and the drop, 2 mm across, 0.25 mm deep
      {"dropletImpact", 5e-05, (0.04 * 0.01 + M_PI * 4e-06) * 0.00025, 0.03},
      // A box of water 18 m by 20 m behind the weir, 1 m deep, under k-epsilon
      {"weirOverflow", 0.01, 18 * 20 * 1, 0.03},
      // A block of water 0.6 x 0.1875 x 0.75 m in a 1 m cube of 32^3 cells, refined as it runs
      {"damBreak3D", 0.005, 0.6 * 0.1875 * 0.75, 0.06},
      // multiphaseInterFoam: the water column over the mercury, 0.1461 x 0.192 m², 0.0146 m
      // deep, on damBreak4phase's cells of 12.7 by 6 to 12.8 mm
      {"damBreak4phase", 0.005, 0.1461 * 0.192 * 0.0146, 0.08},
      // A quadrant of the vessel, which repeats each quarter turn: a quarter of its
      // 3.01378e-4 m³ (checkMesh), the boxes' edges on the blocks' faces along the axes
      {"mixerVessel2D", 0.005, 3.01378e-4 / 4, 0.01},
  };
  for (const auto &example : examples) {
    CaseSetup setup = ::example(QLatin1String(example.name));
    setup.values.set("case/time/endTime", example.end);
    setup.values.set("case/time/writeInterval", example.end);
    setup.values.set("case/run/processors", 1);
    QTemporaryDir run;
    const QString caseDirectory = QStringLiteral(STORM_EXAMPLES_DIR "/") + QLatin1String(example.name) + QStringLiteral("/case");
    SCOPED_TRACE(example.name);
    FoamEnvironment environment(bashrc);
    const auto adapter = IForkAdapter::create(variant, environment.version());
    SolverRegistry registry;
    const auto solver = registry.createSolver(exampleSolver(QLatin1String(example.name)), *adapter);
    ASSERT_TRUE(solver);
    const EffectiveCase effective = solver->interpret(setup);
    DictBuilder builder;
    ASSERT_FALSE(hasErrors(solver->generate(effective, builder)));
    QString error;
    ASSERT_TRUE(writeDictionaries(run.path(), builder, &error)) << error.toStdString();
    ASSERT_TRUE(QFile::copy(caseDirectory + "/system/blockMeshDict", run.filePath("system/blockMeshDict")));
    FoamJobRunner runner;
    runner.setFoamBashrc(bashrc);
    for (const Command &step : QList<Command>{{"blockMesh", {}, {}, false}} + solver->runSteps(effective)) {
      if (step.restoresInitialFields()) {
        ASSERT_TRUE(restoreInitialFields(run.path(), &error)) << error.toStdString();
        continue;
      }
      ASSERT_TRUE(runner.run(step.program, step.arguments, run.path()));
      ASSERT_TRUE(pumpUntil([&] { return !runner.isRunning(); }, 300000));
      ASSERT_EQ(runner.state(), FoamJobRunner::State::Completed)
          << step.program.toStdString() << ": " << readFile(runner.logFilePath()).right(2000).toStdString();
    }
    // The phase volume monitor's first row
    const QString dat = run.filePath(QStringLiteral("postProcessing/phaseVolumes/0/volFieldValue.dat"));
    ASSERT_TRUE(QFile::exists(dat)) << QDir(run.filePath("postProcessing/phaseVolumes/0")).entryList().join(' ').toStdString();
    double volume = -1;
    for (const QString &line : readFile(dat).split('\n')) {
      if (line.startsWith('#') || line.trimmed().isEmpty())
        continue;
      volume = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts).value(1).toDouble();
      break;
    }
    EXPECT_NEAR(volume, example.volume, example.tolerance * example.volume) << readFile(dat).left(400).toStdString();
    // Refined at the free surface: the last time has a mesh of its own, with more cells
    if (QLatin1String(example.name) == QLatin1String("damBreak3D")) {
      QStringList times = QDir(run.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
      times.removeIf([](const QString &time) { bool number = false; time.toDouble(&number); return !number || time == "0"; });
      std::sort(times.begin(), times.end(), [](const QString &a, const QString &b) { return a.toDouble() < b.toDouble(); });
      ASSERT_FALSE(times.isEmpty());
      const QString polyMesh = run.filePath(times.last() + QStringLiteral("/polyMesh"));
      const QString owner = polyMesh + QStringLiteral("/owner");
      ASSERT_TRUE(QFile::exists(owner)) << times.join(' ').toStdString();
      EXPECT_GT(PolyMeshFiles::cells(polyMesh), 32 * 32 * 32);
    }
  }
}

} // namespace

TEST(CaseSliceInstallTest, RefinedMultiphaseRunsOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runRefinedMultiphase(bashrc, FoamEnvironment::Variant::Esi);
}

TEST(CaseSliceInstallTest, RefinedMultiphaseRunsOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runRefinedMultiphase(bashrc, FoamEnvironment::Variant::Foundation);
}

TEST(CaseSliceInstallTest, VolumeOfFluidExamplesRunOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runVoFExamples(bashrc, FoamEnvironment::Variant::Esi);
}

TEST(CaseSliceInstallTest, VolumeOfFluidExamplesRunOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runVoFExamples(bashrc, FoamEnvironment::Variant::Foundation);
}

// interFoam initialised by a sphere, a cylinder, and an STL's inside, and
// multiphaseInterFoam's four phases, on their tutorials' meshes
TEST(CaseSliceInstallTest, VoFSolversRunOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runVoFCases(bashrc, FoamEnvironment::Variant::Esi);
}

TEST(CaseSliceInstallTest, VoFSolversRunOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runVoFCases(bashrc, FoamEnvironment::Variant::Foundation);
}

// interFoam solves the first phase's fraction: the phases' order decides which, and the
// other is its complement, with no field of its own
TEST(CaseSliceTest, InterFoamSolvesTheFirstPhasesFraction) {
  SolverRegistry registry;
  CaseSetup setup = damBreak();
  setup.tree.regions.first().collections["phases"] = QStringList{"air", "water"};
  // damFill's water column, now given as air's complement there
  setup.values.removeWithin("regions/fluid/initialization/damFill/values");
  setup.values.set("regions/fluid/initialization/damFill/values/alpha.air", 0);
  setup.values.set("regions/fluid/initialFields/alpha.air", 1);
  setup.values.set("regions/fluid/patches/atmosphere/alpha.air/inletValue", 1);
  for (const auto &adapter : {esi(), foundation()}) {
    SCOPED_TRACE(adapter->forkKey().toStdString());
    const auto solver = registry.createSolver("interFoam", *adapter);
    const EffectiveCase effective = solver->interpret(setup);
    EXPECT_EQ(sorted(effective.regions.first().fieldNames()), sorted({"U", "p_rgh", "alpha.air"}));
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(effective, builder);
    ASSERT_FALSE(hasErrors(issues)) << errorsOf(issues).join('\n').toStdString();
    EXPECT_EQ(entry(builder, adapter->name(ForkName::VoFPhasesDict), {}, "phases"), QStringLiteral("(air water)"));
    EXPECT_NE(node(builder, "system/fvSolution", {"solvers", "\"alpha.air.*\""}), nullptr);
    EXPECT_FALSE(builder.contains("0.orig/alpha.water"));
    EXPECT_EQ(entry(builder, "0.orig/alpha.air", {}, "internalField"), QStringLiteral("uniform 1"));
    EXPECT_EQ(entry(builder, "0.orig/alpha.air", {"boundaryField", "atmosphere"}, "inletValue"), QStringLiteral("uniform 1"));
  }
}

// multiphaseInterFoam's N phases as damBreak4phase has them in each fork: every phase's
// fraction, its transport, each pair's surface tension, the fractions' controls, and the
// setFields regions giving each fraction
TEST(CaseSliceTest, MultiphaseInterFoamWritesEveryPhaseOnEachFork) {
  SolverRegistry registry;
  CaseSetup setup = damBreak4phase();
  setup.values.set("regions/fluid/pairs/phases/mercury+oil/sigma", 0.05);
  for (const auto &adapter : {esi(), foundation()}) {
    const bool onEsi = adapter->forkKey() == QLatin1String("esi");
    SCOPED_TRACE(adapter->forkKey().toStdString());
    const auto solver = registry.createSolver("multiphaseInterFoam", *adapter);
    const EffectiveCase effective = solver->interpret(setup);
    EXPECT_EQ(sorted(effective.regions.first().fieldNames()),
              sorted({"U", "p_rgh", "alpha.water", "alpha.oil", "alpha.mercury", "alpha.air"}));
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(effective, builder);
    ASSERT_FALSE(hasErrors(issues)) << errorsOf(issues).join('\n').toStdString();

    const QString phases = adapter->name(ForkName::VoFPhasesDict);
    const QString text = QString::fromUtf8(renderFoamDictionary(*builder.find(phases)));
    // Each pair once, in the phases' order
    EXPECT_TRUE(text.contains("(water oil) 0.07")) << text.toStdString();
    EXPECT_TRUE(text.contains("(oil mercury) 0.05")) << text.toStdString();
    EXPECT_TRUE(text.contains("(mercury air) 0.07")) << text.toStdString();
    EXPECT_EQ(text.count(") 0.0"), 6);
    if (onEsi) {
      // A list of each phase's transport, in order
      EXPECT_LT(text.indexOf("water"), text.indexOf("mercury"));
      EXPECT_TRUE(text.contains("transportModel  Newtonian;")) << text.toStdString();
      EXPECT_TRUE(text.contains("rho             13529;")) << text.toStdString();
      EXPECT_FALSE(builder.contains("constant/physicalProperties.water"));
    } else {
      EXPECT_EQ(entry(builder, phases, {}, "phases"), QStringLiteral("(water oil mercury air)"));
      for (const char *phase : {"water", "oil", "mercury", "air"})
        EXPECT_EQ(entry(builder, QStringLiteral("constant/physicalProperties.") + phase, {}, "viscosityModel"), QStringLiteral("constant"))
            << phase;
      EXPECT_EQ(entry(builder, "constant/physicalProperties.mercury", {}, "rho"), QStringLiteral("13529"));
    }
    EXPECT_FALSE(text.contains("sigma "));

    for (const char *phase : {"water", "oil", "mercury", "air"})
      EXPECT_EQ(entry(builder, QStringLiteral("0.orig/alpha.") + phase, {"boundaryField", "leftWall"}, "type"), QStringLiteral("zeroGradient"));
    EXPECT_EQ(entry(builder, "0.orig/alpha.air", {}, "internalField"), QStringLiteral("uniform 1"));
    EXPECT_EQ(entry(builder, "0.orig/alpha.air", {"boundaryField", "atmosphere"}, "inletValue"), QStringLiteral("uniform 1"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "\"alpha.*\""}, "nAlphaSubCycles"), QStringLiteral("4"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "\"alpha.*\""}, "cAlpha"), QStringLiteral("1"));
    EXPECT_FALSE(node(builder, "system/fvSolution", {"solvers", "\"alpha.*\""})->contains("solver"));
    EXPECT_EQ(node(builder, "system/fvSolution", {"solvers", "\"alpha.water.*\""}), nullptr);
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,alpha)"), QStringLiteral("Gauss vanLeer"));
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phirb,alpha)"), QStringLiteral("Gauss linear"));
    EXPECT_EQ(entry(builder, "system/fvSolution", {"PIMPLE"}, "nCorrectors"), QStringLiteral("2"));
    EXPECT_EQ(entry(builder, "system/controlDict", {}, onEsi ? "application" : "solver"),
              onEsi ? QStringLiteral("multiphaseInterFoam") : QStringLiteral("incompressibleMultiphaseVoF"));

    const QString fields = QString::fromUtf8(renderFoamDictionary(*builder.find("system/setFieldsDict")));
    EXPECT_TRUE(fields.contains("volScalarFieldValue alpha.air 1")) << fields.toStdString();
    EXPECT_EQ(fields.count("boxToCell"), 3);
    EXPECT_EQ(fields.count("volScalarFieldValue alpha.mercury"), 4);
  }
  // The wall's interFoam contact angle is not multiphaseInterFoam's
  const auto onEsi = esi();
  const auto solver = registry.createSolver("multiphaseInterFoam", *onEsi);
  const EffectiveCase interpreted = solver->interpret(setup);
  for (const EffectivePatch &patch : interpreted.regions.first().patches) {
    if (patch.role == QLatin1String("wall"))
      EXPECT_FALSE(patch.bcs.value("alpha.water").allowed.contains("constantAlphaContactAngle"));
  }
}

// setFields runs before the solver, after the patches' types, reading its dictionary and
// the fields it sets
TEST(CaseSliceTest, SetFieldsRunsBeforeTheSolverWithTheFieldsItSets) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto solver = registry.createSolver("multiphaseInterFoam", *adapter);
  const StepPipeline pipeline = solver->pipeline(solver->interpret(damBreak4phase()));
  QStringList ids;
  for (const PipelineStep &step : pipeline.steps())
    ids << step.id;
  ASSERT_TRUE(ids.contains("setFields"));
  EXPECT_LT(ids.indexOf("setFields"), ids.indexOf("solve"));
  const PipelineStep &setFields = pipeline.steps()[ids.indexOf("setFields")];
  for (const char *input : {"system/setFieldsDict", "0.orig/alpha.water", "0.orig/alpha.oil", "0.orig/alpha.mercury", "0.orig/alpha.air"})
    EXPECT_TRUE(setFields.inputFiles.contains(input)) << input;
  // Without regions to set, no setFields
  CaseSetup uniform = damBreak4phase();
  uniform.tree.regions.first().collections.remove("initialization");
  QStringList without;
  const StepPipeline uniformPipeline = solver->pipeline(solver->interpret(uniform));
  for (const PipelineStep &step : uniformPipeline.steps())
    without << step.id;
  EXPECT_FALSE(without.contains("setFields"));
}

// What cannot make valid phase fractions is refused: fractions outside 0 to 1, fractions
// that do not sum to 1 inside, in a setFields region (one it does not set keeps its
// starting value), or where they flow in, a negative surface tension, and selectors that
// select nothing
TEST(CaseSliceTest, InvalidFractionsAndSelectorsAreRefused) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto refused = [&](const char *solverId, const CaseSetup &setup, const QString &part) {
    const auto solver = registry.createSolver(solverId, *adapter);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(solver->interpret(setup), builder);
    EXPECT_TRUE(hasMessage(issues, Issue::Severity::Error, part)) << part.toStdString() << ":\n" << errorsOf(issues).join('\n').toStdString();
    EXPECT_TRUE(builder.isEmpty());
  };
  const QString item = "regions/fluid/initialization/damFill";

  CaseSetup above = damBreak();
  above.values.set(item + "/values/alpha.water", 1.5);
  refused("interFoam", above, "Initialization damFill: alpha.water must be between 0 and 1");
  CaseSetup negative = damBreak();
  negative.values.set("regions/fluid/initialFields/alpha.water", -0.1);
  refused("interFoam", negative, "The initial phase fraction (alpha.water) must be between 0 and 1");
  CaseSetup backflow = damBreak();
  backflow.values.set("regions/fluid/patches/atmosphere/alpha.water/inletValue", 2);
  refused("interFoam", backflow, "alpha.water on atmosphere: Value of backflow must be between 0 and 1");
  CaseSetup sigma = damBreak();
  sigma.values.set("regions/fluid/pairs/phases/air+water/sigma", -1);
  refused("interFoam", sigma, "surface tension between air and water");

  CaseSetup inside = damBreak4phase();
  inside.values.set("regions/fluid/initialFields/alpha.air", 0.5);
  refused("multiphaseInterFoam", inside, "The initial phase fractions sum to 0.5");
  CaseSetup partly = damBreak4phase();
  partly.values.remove("regions/fluid/initialization/waterColumn/values/alpha.air");
  refused("multiphaseInterFoam", partly, "Initialization waterColumn: the phase fractions there sum to 2");
  CaseSetup opening = damBreak4phase();
  // Backflow is each fraction's starting value unless set, so air's 1 already sums to 1
  opening.values.set("regions/fluid/patches/atmosphere/alpha.water/inletValue", 1);
  refused("multiphaseInterFoam", opening, "At atmosphere the phase fractions that flow in sum to 2");

  const auto withSelector = [&](const QJsonObject &selector) {
    CaseSetup setup = damBreak();
    setup.values.set(item + "/selector", selector);
    return setup;
  };
  refused("interFoam", withSelector({{"type", "box"}, {"min", QJsonArray{0, 0.3, 0}}, {"max", QJsonArray{1, 0.2, 1}}}),
          "the box's min y (0.3) must be below its max (0.2)");
  refused("interFoam", withSelector({{"type", "sphere"}, {"centre", QJsonArray{0, 0, 0}}, {"radius", 0}}), "the radius must be above 0");
  refused("interFoam",
          withSelector({{"type", "cylinder"}, {"p1", QJsonArray{0, 0, 0}}, {"p2", QJsonArray{0, 0, 0}}, {"radius", 0.1}}),
          "axis has no length");
  refused("interFoam",
          withSelector({{"type", "surface"}, {"geometry", "my tank"}, {"side", "inside"}, {"outsidePoint", QJsonArray{0, 0, 0}}}),
          "name OpenFOAM cannot read");
  refused("interFoam", withSelector({{"type", "surface"}, {"side", "inside"}}), "choose where it applies");
}

// A surface selector: surfaceToCell in both forks, reading the case's copy of the
// project's STL, with the cells on the side chosen; the STL must exist, be closed, and
// have the outside point outside it
TEST(CaseSliceTest, SurfaceSelectorsReadACheckedCopyOfTheProjectsStl) {
  SolverRegistry registry;
  QTemporaryDir project;
  QDir(project.path()).mkpath("geometry");
  ASSERT_TRUE(writeBoxStl(project.filePath("geometry/tank.stl"), {0.35, 0.1, -1}, {0.5, 0.25, 1}));
  CaseSetup setup = damBreak();
  const QString item = "regions/fluid/initialization/damFill";
  setup.values.set(item + "/selector",
                   QJsonObject{{"type", "surface"}, {"geometry", "tank"}, {"side", "outside"}, {"outsidePoint", QJsonArray{0.05, 0.5, 0.007}}});
  for (const auto &adapter : {esi(), foundation()}) {
    SCOPED_TRACE(adapter->forkKey().toStdString());
    const auto solver = registry.createSolver("interFoam", *adapter);
    const EffectiveCase effective = solver->interpret(setup);
    DictBuilder builder;
    ASSERT_FALSE(hasErrors(solver->generate(effective, builder)));
    const DictNode *fields = node(builder, "system/setFieldsDict", {});
    const QString text = QString::fromUtf8(renderFoamDictionary(*builder.find("system/setFieldsDict")));
    EXPECT_TRUE(text.contains("surfaceToCell")) << text.toStdString();
    EXPECT_TRUE(text.contains("file            \"$FOAM_CASE/constant/triSurface/selectors/tank.stl\";")) << text.toStdString();
    EXPECT_TRUE(text.contains("outsidePoints   ((0.05 0.5 0.007));")) << text.toStdString();
    EXPECT_TRUE(text.contains("includeInside   false;")) << text.toStdString();
    EXPECT_TRUE(text.contains("includeOutside  true;")) << text.toStdString();
    EXPECT_NE(fields, nullptr);
    EXPECT_EQ(InitializationSurfaces::names(effective), QStringList{"tank"});
    EXPECT_TRUE(InitializationSurfaces::check(effective, project.path()).isEmpty());
  }
  const auto onEsi = esi();
  const auto solver = registry.createSolver("interFoam", *onEsi);
  QTemporaryDir caseDir;
  QString error;
  ASSERT_TRUE(InitializationSurfaces::copy(solver->interpret(setup), project.path(), caseDir.path(), &error)) << error.toStdString();
  EXPECT_EQ(readFile(caseDir.filePath("constant/triSurface/selectors/tank.stl")), readFile(project.filePath("geometry/tank.stl")));

  const auto problem = [&](const CaseSetup &changed, const QString &part) {
    const QList<Issue> issues = InitializationSurfaces::check(solver->interpret(changed), project.path());
    EXPECT_TRUE(hasMessage(issues, Issue::Severity::Error, part)) << part.toStdString();
  };
  CaseSetup inside = setup;
  inside.values.set(item + "/selector/outsidePoint", QJsonArray{0.4, 0.2, 0});
  inside.values.set(item + "/selector",
                    QJsonObject{{"type", "surface"}, {"geometry", "tank"}, {"side", "inside"}, {"outsidePoint", QJsonArray{0.4, 0.2, 0}}});
  problem(inside, "the outside point (0.4 0.2 0) is inside tank");
  CaseSetup missing = setup;
  missing.values.set(item + "/selector",
                     QJsonObject{{"type", "surface"}, {"geometry", "lake"}, {"side", "inside"}, {"outsidePoint", QJsonArray{0, 0, 0}}});
  problem(missing, "the project has no STL lake");
  // An open box: one face left out
  QFile open(project.filePath("geometry/open.stl"));
  ASSERT_TRUE(open.open(QIODevice::WriteOnly));
  const QByteArray closed = readFile(project.filePath("geometry/tank.stl"));
  open.write(closed.left(closed.indexOf("  facet", closed.indexOf("endfacet") + 1)) + "endsolid box\n");
  open.close();
  CaseSetup notClosed = setup;
  notClosed.values.set(item + "/selector",
                       QJsonObject{{"type", "surface"}, {"geometry", "open"}, {"side", "inside"}, {"outsidePoint", QJsonArray{0, 0, 0}}});
  problem(notClosed, "open is not a closed surface");
}

TEST(CaseSliceTest, AMovedSurfaceSelectorReadsAMovedCopyAndIsCheckedWhereItIs) {
  SolverRegistry registry;
  QTemporaryDir project;
  QDir(project.path()).mkpath("geometry");
  ASSERT_TRUE(writeBoxStl(project.filePath("geometry/tank.stl"), {0, 0, -1}, {0.1, 0.1, 1}));
  CaseSetup setup = damBreak();
  const QString item = "regions/fluid/initialization/damFill";
  // Moved 0.3 along x and twice as large: x from 0.25 to 0.45
  const QJsonObject selector{{"type", "surface"}, {"geometry", "tank"}, {"side", "inside"}, {"outsidePoint", QJsonArray{0.05, 0.5, 0.007}},
                             {"translate", QJsonArray{0.3, 0, 0}}, {"scale", 2}};
  setup.values.set(item + "/selector", selector);
  const auto onEsi = esi();
  const auto solver = registry.createSolver("interFoam", *onEsi);
  const EffectiveCase effective = solver->interpret(setup);
  DictBuilder builder;
  ASSERT_FALSE(hasErrors(solver->generate(effective, builder)));
  const QString copyName = Selector::surfaceCopyName(selector);
  ASSERT_TRUE(copyName.startsWith("tank_moved_"));
  const QString text = QString::fromUtf8(renderFoamDictionary(*builder.find("system/setFieldsDict")));
  EXPECT_TRUE(text.contains("\"$FOAM_CASE/constant/triSurface/selectors/" + copyName + ".stl\"")) << text.toStdString();
  EXPECT_TRUE(InitializationSurfaces::check(effective, project.path()).isEmpty());

  QTemporaryDir caseDir;
  QString error;
  ASSERT_TRUE(InitializationSurfaces::copy(effective, project.path(), caseDir.path(), &error)) << error.toStdString();
  std::array<double, 3> low{}, high{};
  ASSERT_TRUE(stlBounds(caseDir.filePath("constant/triSurface/selectors/" + copyName + ".stl"), low, high));
  EXPECT_NEAR(low[0], 0.25, 1e-9);
  EXPECT_NEAR(high[0], 0.45, 1e-9);
  EXPECT_NEAR(high[2], 2, 1e-9);

  // A point inside the moved surface, though outside the file's, swaps inside and outside
  CaseSetup inside = setup;
  QJsonObject wrong = selector;
  wrong.insert("outsidePoint", QJsonArray{0.4, 0.05, 0});
  inside.values.set(item + "/selector", wrong);
  EXPECT_TRUE(hasMessage(InitializationSurfaces::check(solver->interpret(inside), project.path()), Issue::Severity::Error,
                         "is inside tank"));
}

// The flange example's files on each fork, as basic/laplacianFoam/flange has them: DT from
// the material (κ / (ρ Cp) = 160 / (8000 × 500)) with its name and dimensions, which
// both forks read, in transportProperties or Foundation's physicalProperties; a fixed
// step; laplacian(DT,T); PCG for T; and SIMPLE's two non-orthogonal correctors
TEST(CaseSliceTest, TheFlangeExampleConductsHeatOnBothForks) {
  const CaseSetup setup = example(QStringLiteral("flange"));
  ASSERT_FALSE(setup.values.isEmpty());
  SolverRegistry registry;
  for (const auto &adapter : {esi(), foundation()}) {
    const bool onEsi = adapter->forkKey() == QLatin1String("esi");
    const auto solver = registry.createSolver("laplacianFoam", *adapter);
    const EffectiveCase effective = solver->interpret(setup);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(effective, builder);
    for (const Issue &issue : issues)
      EXPECT_NE(issue.severity, Issue::Severity::Error) << issue.message.toStdString();
    const QString properties = onEsi ? "constant/transportProperties" : "constant/physicalProperties";
    EXPECT_EQ(entry(builder, properties, {}, "DT"), "DT [0 2 -1 0 0 0 0] 4e-05");
    EXPECT_EQ(entry(builder, "system/controlDict", {}, "application"), "laplacianFoam");
    EXPECT_EQ(entry(builder, "system/controlDict", {}, "writeControl"), "runTime");
    EXPECT_EQ(entry(builder, "system/controlDict", {}, "deltaT"), "0.005");
    EXPECT_TRUE(entry(builder, "system/controlDict", {}, "adjustTimeStep").isEmpty());
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"ddtSchemes"}, "default"), "Euler");
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"laplacianSchemes"}, "laplacian(DT,T)"), "Gauss linear corrected");
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "T"}, "solver"), "PCG");
    EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "nNonOrthogonalCorrectors"), "2");
    EXPECT_EQ(entry(builder, "0/T", {"boundaryField", "bore"}, "type"), "fixedValue");
    EXPECT_EQ(entry(builder, "0/T", {"boundaryField", "bore"}, "value"), "uniform 573");
    EXPECT_EQ(entry(builder, "0/T", {"boundaryField", "outerSurface"}, "type"), "zeroGradient");
    EXPECT_EQ(entry(builder, "0/T", {}, "internalField"), "uniform 273");
    // Its monitors, and no flow's: a solid has no flux for a Courant number
    EXPECT_NE(node(builder, "system/controlDict", {"functions", "core"}), nullptr);
    EXPECT_NE(node(builder, "system/controlDict", {"functions", "meanT"}), nullptr);
    EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "residuals"}, "fields"), "(T)");
    EXPECT_FALSE(builder.contains("constant/turbulenceProperties"));
    EXPECT_FALSE(builder.contains("constant/momentumTransport"));
  }
}

// A solid's patches are walls (or constraints): one without a role is a wall, an inlet is
// refused, and its material must give a thermal diffusivity
TEST(CaseSliceTest, ASolidHasOnlyWallsAndNeedsItsMaterialsProperties) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto solver = registry.createSolver("laplacianFoam", *adapter);
  CaseSetup setup;
  RegionScope &region = setup.tree.regions.first();
  region.type = QStringLiteral("solid");
  region.patches = {QStringLiteral("hot"), QStringLiteral("cold"), QStringLiteral("sides")};
  setRole(setup, region.name, QStringLiteral("sides"), QStringLiteral("empty"));
  setup.values.set(ScopePath::region(region.name) + QStringLiteral("/material"), QStringLiteral("Copper"));
  EffectiveCase effective = solver->interpret(setup);
  QList<Issue> issues = solver->validate(effective);
  EXPECT_TRUE(errorsOf(issues).isEmpty()) << errorsOf(issues).join('\n').toStdString();
  const auto roleOf = [&effective](const QString &name) {
    for (const EffectivePatch &patch : effective.regions.first().patches) {
      if (patch.name == name)
        return patch.role;
    }
    return QString();
  };
  EXPECT_EQ(roleOf("hot"), QStringLiteral("wall"));
  EXPECT_EQ(roleOf("sides"), QStringLiteral("empty"));
  DictBuilder builder;
  solver->generate(effective, builder);
  // Copper: 401 / (8960 × 385)
  EXPECT_EQ(entry(builder, "constant/transportProperties", {}, "DT"), "DT [0 2 -1 0 0 0 0] 0.000116245");

  setRole(setup, region.name, QStringLiteral("hot"), QStringLiteral("inlet"));
  EXPECT_TRUE(hasMessage(solver->validate(solver->interpret(setup)), Issue::Severity::Error, "a solid has only walls"));
  setRole(setup, region.name, QStringLiteral("hot"), QStringLiteral("wall"));
  setup.materials.append({QStringLiteral("Foam"), QStringLiteral("solid"), QJsonObject{{"rho", 30}, {"Cp", 1400}, {"kappa", 0}}});
  setup.values.set(ScopePath::region(region.name) + QStringLiteral("/material"), QStringLiteral("Foam"));
  EXPECT_TRUE(hasMessage(solver->validate(solver->interpret(setup)), Issue::Severity::Error, "kappa must be above 0"));
}

// The gyroid lattice: laplacianFoam made steady (steadyState ddt) by overrides, GAMG for T,
// the snapped mesh's limited schemes, and 50 W in at the bottom as a fixed gradient q / k
TEST(CaseSliceTest, TheGyroidLatticeExampleIsSteadyConduction) {
  const CaseSetup setup = example(QStringLiteral("gyroidLattice"));
  ASSERT_FALSE(setup.values.isEmpty());
  SolverRegistry registry;
  for (const auto &adapter : {esi(), foundation()}) {
    const auto solver = registry.createSolver("laplacianFoam", *adapter);
    const EffectiveCase effective = solver->interpret(setup);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(effective, builder);
    for (const Issue &issue : issues)
      EXPECT_NE(issue.severity, Issue::Severity::Error) << issue.message.toStdString();
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"ddtSchemes"}, "default"), "steadyState");
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"laplacianSchemes"}, "laplacian(DT,T)"), "Gauss linear limited corrected 0.5");
    EXPECT_EQ(entry(builder, "system/fvSchemes", {"snGradSchemes"}, "default"), "limited corrected 0.5");
    EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "T"}, "solver"), "GAMG");
    EXPECT_TRUE(entry(builder, "system/fvSolution", {"solvers", "T"}, "preconditioner").isEmpty());
    EXPECT_EQ(entry(builder, "0/T", {"boundaryField", "bottom"}, "type"), "fixedGradient");
    EXPECT_EQ(entry(builder, "0/T", {"boundaryField", "bottom"}, "gradient"), "uniform 433.106");
    EXPECT_EQ(entry(builder, "0/T", {"boundaryField", "top"}, "value"), "uniform 300");
    // 130 / (2670 × 900)
    const QString properties = adapter->forkKey() == QLatin1String("esi") ? "constant/transportProperties" : "constant/physicalProperties";
    EXPECT_EQ(entry(builder, properties, {}, "DT"), "DT [0 2 -1 0 0 0 0] 5.4099e-05");
    EXPECT_NE(node(builder, "system/controlDict", {"functions", "bottomTmax"}), nullptr);
    EXPECT_EQ(entry(builder, "system/decomposeParDict", {}, "numberOfSubdomains"), "4");
  }
}

TEST(CaseSliceTest, ConjugateHeatTransferWritesEachRegionsCaseOnEsi) {
  SolverRegistry registry;
  const auto onEsi = esi();
  const auto cht = registry.createSolver("chtMultiRegionSimpleFoam", *onEsi);
  CaseSetup setup = heatedPipe();
  // Water of constant density, as a heat exchanger's
  setup.values.set("regions/fluid/material", "Water");
  setup.values.set(ScopePath::moduleOption("fluid", "compressibleFlow", "equationOfState"), "rhoConst");
  const EffectiveCase effective = cht->interpret(setup);

  // The whole case on ESI (v2606 snappyMultiRegionHeater's files), run by
  // CaseSliceInstallTest... on a split mesh in the app
  DictBuilder preview;
  const QList<Issue> issues = cht->generate(effective, preview);
  EXPECT_TRUE(errorsOf(issues).isEmpty()) << errorsOf(issues).join('\n').toStdString();
  // The solid's p is not solved, so nothing warns of its level
  EXPECT_FALSE(hasMessage(issues, Issue::Severity::Warning, "No patch of solid"));
  EXPECT_EQ(entry(preview, "constant/fluid/thermophysicalProperties", {"thermoType"}, "equationOfState"), "rhoConst");
  EXPECT_EQ(entry(preview, "constant/fluid/thermophysicalProperties", {"mixture", "equationOfState"}, "rho"), "998.2");
  EXPECT_EQ(entry(preview, "constant/solid/thermophysicalProperties", {"thermoType"}, "type"), "heSolidThermo");
  EXPECT_EQ(entry(preview, "constant/solid/thermophysicalProperties", {"mixture", "transport"}, "kappa"), "80");
  EXPECT_EQ(entry(preview, "constant/g", {}, "dimensions"), "[0 1 -2 0 0 0 0]");
  EXPECT_FALSE(preview.contains("constant/fluid/g"));
  EXPECT_EQ(entry(preview, "system/fvSolution", {"PIMPLE"}, "nOuterCorrectors"), "1");
  EXPECT_NE(node(preview, "system/fvSchemes", {"ddtSchemes"}), nullptr);
  EXPECT_EQ(entry(preview, "system/fluid/fvSolution", {"SIMPLE"}, "nNonOrthogonalCorrectors"), "1");
  EXPECT_EQ(entry(preview, "system/solid/fvSolution", {"solvers", "h"}, "solver"), "GAMG");
  EXPECT_EQ(entry(preview, "system/solid/fvSolution", {"relaxationFactors", "equations"}, "h"), "1");
  EXPECT_EQ(entry(preview, "0/solid/p", {"boundaryField", "solid_to_fluid"}, "type"), "calculated");
  for (const char *region : {"fluid", "solid"}) {
    const QString schemes = QStringLiteral("system/%1/fvSchemes").arg(region);
    EXPECT_EQ(entry(preview, schemes, {"laplacianSchemes"}, "default"), "Gauss linear limited corrected 0.33") << region;
    EXPECT_EQ(entry(preview, schemes, {"snGradSchemes"}, "default"), "limited corrected 0.33") << region;
  }
  const QStringList paths = preview.paths();
  for (const QString &path : {"constant/regionProperties", "system/controlDict", "system/fluid/fvSchemes",
                              "system/fluid/fvSolution", "system/solid/fvSchemes", "system/solid/fvSolution", "0/fluid/T",
                              "0/fluid/U", "0/fluid/p", "0/solid/T"})
    EXPECT_TRUE(paths.contains(path)) << path.toStdString();
  EXPECT_FALSE(paths.contains("0/T"));
  EXPECT_FALSE(paths.contains("0/solid/U"));
  EXPECT_TRUE(text(preview, "constant/regionProperties").contains("regions\n(\n    fluid (fluid)\n    solid (solid)\n);"));
  EXPECT_EQ(entry(preview, "0/fluid/T", {"boundaryField", "fluid_to_solid"}, "type"),
            QStringLiteral("compressible::turbulentTemperatureCoupledBaffleMixed"));
  EXPECT_EQ(entry(preview, "0/fluid/T", {"boundaryField", "fluid_to_solid"}, "Tnbr"), QStringLiteral("T"));
  EXPECT_EQ(entry(preview, "0/fluid/T", {"boundaryField", "fluid_to_solid"}, "kappaMethod"), QStringLiteral("fluidThermo"));
  EXPECT_EQ(entry(preview, "0/solid/T", {"boundaryField", "solid_to_fluid"}, "kappaMethod"), QStringLiteral("solidThermo"));
  EXPECT_EQ(entry(preview, "0/solid/T", {"boundaryField", "outerWall"}, "type"), QStringLiteral("zeroGradient"));
  EXPECT_EQ(cht->runSteps(effective).first(), (Command{"splitMeshRegions", {"-cellZones", "-overwrite"}, {}, false}));

  // Foundation names the regions' solvers in controlDict, and couples T its own way; its
  // solid (constSolidThermo, solving e) is not written yet, so nothing is
  const auto onFoundation = foundation();
  const auto multiRun = registry.createSolver("chtMultiRegionSimpleFoam", *onFoundation);
  DictBuilder foundationWritten;
  const QList<Issue> foundationIssues = multiRun->generate(multiRun->interpret(heatedPipe()), foundationWritten);
  EXPECT_TRUE(foundationWritten.isEmpty());
  EXPECT_TRUE(std::any_of(foundationIssues.cbegin(), foundationIssues.cend(),
                          [](const Issue &issue) { return issue.message.startsWith("not implemented yet: "); }));
  DictBuilder foundationPreview;
  multiRun->preview(multiRun->interpret(heatedPipe()), foundationPreview);
  EXPECT_FALSE(foundationPreview.contains("constant/regionProperties"));
  EXPECT_EQ(entry(foundationPreview, "system/controlDict", {}, "application"), QStringLiteral("foamMultiRun"));
  EXPECT_EQ(entry(foundationPreview, "system/controlDict", {"regionSolvers"}, "solid"), QStringLiteral("solid"));
  EXPECT_EQ(entry(foundationPreview, "0/fluid/T", {"boundaryField", "fluid_to_solid"}, "type"), QStringLiteral("coupledTemperature"));
}

// multiphaseInterFoam's contact angle: one angle between every pair, as ESI's thetaProperties
// of every pair on each fraction, Foundation's contactAngleProperties of each other phase
TEST(CaseSliceTest, AMultiphaseWallTakesAContactAngleBetweenEveryPair) {
  CaseSetup setup = damBreak4phase();
  for (const char *phase : {"water", "oil", "mercury", "air"}) {
    setup.values.set(QStringLiteral("regions/fluid/patches/lowerWall/alpha.") + phase + "/type", "multiphaseContactAngle");
    setup.values.set(QStringLiteral("regions/fluid/patches/lowerWall/alpha.") + phase + "/theta0", 70);
  }
  SolverRegistry registry;
  for (const auto &adapter : {cases::esi(), cases::foundation()}) {
    const auto solver = registry.createSolver("multiphaseInterFoam", *adapter);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(solver->interpret(setup), builder);
    ASSERT_FALSE(hasErrors(issues)) << errorsOf(issues).join('\n').toStdString();
    const QStringList floor{"boundaryField", "lowerWall"};
    EXPECT_EQ(entry(builder, "0.orig/alpha.oil", floor, "type"), "alphaContactAngle");
    if (adapter->forkKey() == QLatin1String("esi")) {
      const QString pairs = entry(builder, "0.orig/alpha.oil", floor, "thetaProperties");
      for (const char *pair : {"(water oil) 70 0 0 0", "(water air) 70 0 0 0", "(mercury air) 70 0 0 0"})
        EXPECT_TRUE(pairs.contains(QLatin1String(pair))) << pair << " in " << pairs.toStdString();
    } else {
      const QStringList angles{"boundaryField", "lowerWall", "contactAngleProperties"};
      // Through oil: against water, listed before it, 180 - 70; against air, after it, 70
      EXPECT_EQ(entry(builder, "0.orig/alpha.oil", angles + QStringList{"water"}, "theta0"), "110");
      EXPECT_EQ(entry(builder, "0.orig/alpha.oil", angles + QStringList{"air"}, "theta0"), "70");
      EXPECT_EQ(entry(builder, "0.orig/alpha.water", angles + QStringList{"oil"}, "theta0"), "70");
      EXPECT_TRUE(entry(builder, "0.orig/alpha.oil", angles + QStringList{"oil"}, "theta0").isEmpty());
    }
  }
}

// The atmosphere of a free surface: offered with volume of fluid only; what flows back in
// is the gas, the last phase (interFoam's fraction 0 there, multiphaseInterFoam's air 1)
TEST(CaseSliceTest, AnAtmosphereLetsTheGasBackIn) {
  SolverRegistry registry;
  const BlueprintInterpreter interpreter(registry.catalog());
  const SolverDefinition *inter = registry.definition("interFoam");
  const SolverDefinition *multi = registry.definition("multiphaseInterFoam");
  CaseSetup two = damBreak();
  const EffectiveCase before = interpreter.interpret(*inter, two);
  EXPECT_TRUE(interpreter.presetFits("atmosphere", &before.regions.first()));
  EXPECT_FALSE(interpreter.presetFits("atmosphere", &interpreter.interpret(*registry.definition("simpleFoam"), pitzDaily("kEpsilon")).regions.first()));
  ASSERT_FALSE(hasErrors(interpreter.applyPreset(*inter, two, "fluid", "atmosphere", "atmosphere", {})));
  const QString patch = ScopePath::patch("fluid", "atmosphere");
  EXPECT_EQ(two.values.value(patch + "/role").toString(), "opening");
  EXPECT_EQ(two.values.value(patch + "/p_rgh/type").toString(), "totalPressure");
  EXPECT_EQ(two.values.value(patch + "/U/type").toString(), "pressureInletOutletVelocity");
  EXPECT_EQ(two.values.value(patch + "/alpha.water/type").toString(), "inletOutlet");
  EXPECT_EQ(two.values.value(patch + "/alpha.water/inletValue").toDouble(), 0);

  CaseSetup four = damBreak4phase();
  ASSERT_FALSE(hasErrors(interpreter.applyPreset(*multi, four, "fluid", "atmosphere", "atmosphere", {})));
  EXPECT_EQ(four.values.value(patch + "/alpha.air/inletValue").toDouble(), 1);
  for (const char *phase : {"water", "oil", "mercury"})
    EXPECT_EQ(four.values.value(patch + "/alpha." + phase + "/inletValue").toDouble(), 0) << phase;
  // And the fractions that flow in sum to 1, so the case has no error
  const auto adapter = cases::esi();
  const auto solver = registry.createSolver("multiphaseInterFoam", *adapter);
  DictBuilder builder;
  EXPECT_FALSE(hasErrors(solver->generate(solver->interpret(four), builder)));
}

// A Phase Inlet: one phase fills the inlet, its fraction 1 and every other 0; for interFoam
// the second phase (air) is its solved fraction at 0
TEST(CaseSliceTest, APhaseInletBringsInOnePhase) {
  SolverRegistry registry;
  const BlueprintInterpreter interpreter(registry.catalog());
  const SolverDefinition *inter = registry.definition("interFoam");
  const SolverDefinition *multi = registry.definition("multiphaseInterFoam");
  EXPECT_FALSE(interpreter.presetFits("phaseInlet", &interpreter.interpret(*registry.definition("simpleFoam"), pitzDaily("kEpsilon")).regions.first()));
  const QString patch = ScopePath::patch("fluid", "atmosphere");

  CaseSetup four = damBreak4phase();
  ASSERT_FALSE(hasErrors(interpreter.applyPreset(*multi, four, "fluid", "atmosphere", "phaseInlet",
                                                 {{"phase", "alpha.oil"}, {"mode", "normalSpeed"}, {"amount", 0.5}})));
  EXPECT_EQ(four.values.value(patch + "/role").toString(), "inlet");
  EXPECT_EQ(four.values.value(patch + "/U/type").toString(), "surfaceNormalFixedValue");
  EXPECT_EQ(four.values.value(patch + "/U/speed").toDouble(), 0.5);
  EXPECT_EQ(four.values.value(patch + "/p_rgh/type").toString(), "fixedFluxPressure");
  for (const char *phase : {"water", "oil", "mercury", "air"}) {
    EXPECT_EQ(four.values.value(patch + "/alpha." + phase + "/type").toString(), "fixedValue") << phase;
    EXPECT_EQ(four.values.value(patch + "/alpha." + phase + "/value").toDouble(), QLatin1String(phase) == QLatin1String("oil") ? 1 : 0) << phase;
  }
  // The fractions that flow in sum to 1: no error, and 0/alpha.oil fixed at 1 there
  const auto adapter = cases::esi();
  const auto solver = registry.createSolver("multiphaseInterFoam", *adapter);
  DictBuilder builder;
  EXPECT_FALSE(hasErrors(solver->generate(solver->interpret(four), builder)));
  const QString oil = QString::fromUtf8(renderFoamDictionary(*builder.find("0.orig/alpha.oil")));
  EXPECT_TRUE(oil.contains(QRegularExpression(QStringLiteral(R"(atmosphere\s*\{\s*type\s+fixedValue;\s*value\s+uniform 1;)")))) << oil.toStdString();

  // By default the first phase; interFoam's air is its water fraction at 0
  CaseSetup two = damBreak();
  ASSERT_FALSE(hasErrors(interpreter.applyPreset(*inter, two, "fluid", "atmosphere", "phaseInlet", {})));
  EXPECT_EQ(two.values.value(patch + "/alpha.water/value").toDouble(), 1);
  ASSERT_FALSE(hasErrors(interpreter.applyPreset(*inter, two, "fluid", "atmosphere", "phaseInlet", {{"phase", "alpha.air"}})));
  EXPECT_EQ(two.values.value(patch + "/alpha.water/value").toDouble(), 0);
}

// multiphaseInterFoam under LES (no tutorial of either fork has it): Smagorinsky with its
// filter width, k for the subgrid scale, and its wall functions, without errors
TEST(CaseSliceTest, MultiphaseUnderLesGeneratesItsTurbulence) {
  for (const auto &adapter : {cases::esi(), cases::foundation()}) {
    SCOPED_TRACE(adapter->forkKey().toStdString());
    CaseSetup four = damBreak4phase();
    four.values.set("regions/fluid/modules/turbulence/model", "Smagorinsky");
    SolverRegistry registry;
    const auto solver = registry.createSolver("multiphaseInterFoam", *adapter);
    const EffectiveCase effective = solver->interpret(four);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(effective, builder);
    ASSERT_FALSE(hasErrors(issues)) << errorsOf(issues).join('\n').toStdString();
    const QString turbulence = adapter->forkKey() == QLatin1String("esi") ? "constant/turbulenceProperties" : "constant/momentumTransport";
    EXPECT_EQ(entry(builder, turbulence, {}, "simulationType"), "LES");
    EXPECT_FALSE(entry(builder, turbulence, {"LES"}, "delta").isEmpty());
    EXPECT_TRUE(builder.contains("0.orig/nut"));
  }
}

// Refinement follows the phase chosen: multiphaseInterFoam's mercury, not the first phase
TEST(CaseSliceTest, RefinementFollowsThePhaseChosen) {
  for (const auto &adapter : {cases::esi(), cases::foundation()}) {
    CaseSetup four = damBreak4phase();
    four.values.set("regions/fluid/modules/vof/refineInterface", true);
    SolverRegistry registry;
    const auto solver = registry.createSolver("multiphaseInterFoam", *adapter);
    DictBuilder first;
    ASSERT_FALSE(hasErrors(solver->generate(solver->interpret(four), first)));
    EXPECT_TRUE(QString::fromUtf8(renderFoamDictionary(*first.find("constant/dynamicMeshDict"))).contains("alpha.water"));
    four.values.set("regions/fluid/modules/vof/refinePhase", "alpha.mercury");
    DictBuilder chosen;
    ASSERT_FALSE(hasErrors(solver->generate(solver->interpret(four), chosen)));
    const QString dict = QString::fromUtf8(renderFoamDictionary(*chosen.find("constant/dynamicMeshDict")));
    EXPECT_TRUE(dict.contains("alpha.mercury")) << dict.toStdString();
    EXPECT_FALSE(dict.contains("alpha.water")) << dict.toStdString();
  }
}

// The volume-of-fluid examples: each generates on both forks without errors, with what
// makes it what it is: a level written as a rotated box, the Atmosphere preset, a drop's
// own velocity, the interface's Courant number, phase volumes, and a rotating zone
TEST(CaseSliceTest, TheVolumeOfFluidExamplesGenerateTheirCases) {
  for (const QString &name : {QStringLiteral("damBreak"), QStringLiteral("sloshingTank"), QStringLiteral("risingBubble"),
                              QStringLiteral("dropletImpact"), QStringLiteral("mixingTank"), QStringLiteral("weirOverflow"),
                              QStringLiteral("damBreak3D"), QStringLiteral("damBreak4phase"),
                              QStringLiteral("mixerVessel2D")}) {
    const CaseSetup setup = example(name);
    ASSERT_FALSE(setup.values.isEmpty()) << name.toStdString();
    for (const auto &adapter : {cases::esi(), cases::foundation()}) {
      SolverRegistry registry;
      const auto solver = registry.createSolver(exampleSolver(name), *adapter);
      ASSERT_TRUE(solver) << name.toStdString();
      const EffectiveCase effective = solver->interpret(setup);
      DictBuilder builder;
      const QList<Issue> issues = solver->generate(effective, builder);
      for (const Issue &issue : issues)
        EXPECT_NE(issue.severity, Issue::Severity::Error) << name.toStdString() << ": " << issue.message.toStdString();
      const QString fields = builder.find("system/setFieldsDict") ? QString::fromUtf8(renderFoamDictionary(*builder.find("system/setFieldsDict")))
                                                                  : QString();
      const QString control = QString::fromUtf8(renderFoamDictionary(*builder.find("system/controlDict")));
      EXPECT_TRUE(control.contains(QRegularExpression(QStringLiteral(R"(maxAlphaCo\s+(1|0\.5|0\.2);)")))) << name.toStdString();
      // Phase volumes: the solved fraction's integral
      EXPECT_TRUE(control.contains(QStringLiteral("volIntegrate"))) << name.toStdString();
      EXPECT_TRUE(control.contains(QRegularExpression(QStringLiteral(R"(fields\s+\(alpha\.(water|liquid)( alpha\.\w+)*\);)"))))
          << name.toStdString() << control.toStdString();
      if (name == QLatin1String("sloshingTank") || name == QLatin1String("dropletImpact") || name == QLatin1String("mixingTank"))
        EXPECT_TRUE(fields.contains(QStringLiteral("rotatedBoxToCell"))) << name.toStdString() << fields.toStdString();
      if (name == QLatin1String("dropletImpact"))
        EXPECT_TRUE(fields.contains(QStringLiteral("volVectorFieldValue U (0 0 -2)"))) << fields.toStdString();
      if (name == QLatin1String("damBreak") || name == QLatin1String("dropletImpact") || name == QLatin1String("mixingTank")) {
        const QString alpha = QString::fromUtf8(renderFoamDictionary(*builder.find("0.orig/alpha.water")));
        EXPECT_TRUE(alpha.contains(QRegularExpression(QStringLiteral(R"(atmosphere\s*\{\s*type\s+inletOutlet;)")))) << alpha.toStdString();
        const QString prgh = QString::fromUtf8(renderFoamDictionary(*builder.find("0.orig/p_rgh")));
        EXPECT_TRUE(prgh.contains(QRegularExpression(QStringLiteral(R"(atmosphere\s*\{\s*type\s+totalPressure;)")))) << prgh.toStdString();
      }
      // Hysing's test case 1: the surface tension the pair is keyed by, alphabetically
      if (name == QLatin1String("risingBubble")) {
        const QString phases = adapter->forkKey() == QLatin1String("esi") ? "constant/transportProperties" : "constant/phaseProperties";
        EXPECT_EQ(entry(builder, phases, {}, "sigma"), "24.5");
      }
      // Refinement at the free surface: ESI's dynamicRefineFvMesh, Foundation's refiner
      if (name == QLatin1String("damBreak3D")) {
        ASSERT_TRUE(builder.find("constant/dynamicMeshDict")) << adapter->forkKey().toStdString();
        // In parallel ESI rebuilds each time's mesh before its fields (reconstructParMesh);
        // 12's reconstructPar does both
        QStringList programs;
        for (const Command &step : solver->runSteps(effective))
          programs << step.program;
        const qsizetype mesh = programs.indexOf("reconstructParMesh");
        if (adapter->forkKey() == QLatin1String("esi")) {
          ASSERT_GE(mesh, 0) << programs.join(' ').toStdString();
          EXPECT_EQ(programs.indexOf("reconstructPar"), mesh + 1);
        } else {
          EXPECT_LT(mesh, 0);
        }
        if (adapter->forkKey() == QLatin1String("esi")) {
          EXPECT_EQ(entry(builder, "constant/dynamicMeshDict", {}, "dynamicFvMesh"), "dynamicRefineFvMesh");
          EXPECT_EQ(entry(builder, "constant/dynamicMeshDict", {}, "field"), "alpha.water");
          EXPECT_EQ(entry(builder, "constant/dynamicMeshDict", {}, "maxRefinement"), "1");
          EXPECT_TRUE(entry(builder, "constant/dynamicMeshDict", {}, "correctFluxes").contains("(alphaPhi0.water none)"));
        } else {
          EXPECT_EQ(entry(builder, "constant/dynamicMeshDict", {"topoChanger"}, "type"), "refiner");
          EXPECT_EQ(entry(builder, "constant/dynamicMeshDict", {"topoChanger"}, "field"), "alpha.water");
          EXPECT_EQ(entry(builder, "constant/dynamicMeshDict", {"topoChanger"}, "maxCells"), "200000");
        }
      } else {
        EXPECT_FALSE(builder.find("constant/dynamicMeshDict")) << name.toStdString();
      }
      // The mixer vessel: the mesh's own rotor zone turning, the tutorial's PIMPLE and
      // momentum convection, and gravity along the empty direction
      if (name == QLatin1String("mixerVessel2D")) {
        EXPECT_EQ(entry(builder, "constant/MRFProperties", {"rotor"}, "cellZone"), "rotor");
        EXPECT_TRUE(entry(builder, "constant/MRFProperties", {"rotor"}, "omega").contains("2.2831853"));
        EXPECT_FALSE(builder.find("system/topoSetDict"));
        EXPECT_EQ(entry(builder, "system/fvSolution", {"PIMPLE"}, "momentumPredictor"), "no");
        EXPECT_EQ(entry(builder, "system/fvSolution", {"PIMPLE"}, "nCorrectors"), "4");
        EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(rhoPhi,U)"), "Gauss limitedLinearV 1");
        EXPECT_EQ(entry(builder, "0.orig/alpha.oil", {"boundaryField", "rotor"}, "type"), "zeroGradient");
        // The blades turn with the zone: ESI's by themselves, the Foundation's by MRFnoSlip,
        // without which it stops; so there a rotating zone with no such wall is an error
        const bool esi = adapter->forkKey() == QLatin1String("esi");
        EXPECT_EQ(entry(builder, "0.orig/U", {"boundaryField", "rotor"}, "type"), esi ? "noSlip" : "MRFnoSlip");
        EXPECT_EQ(entry(builder, "0.orig/U", {"boundaryField", "stator"}, "type"), "noSlip");
        CaseSetup still = setup;
        still.values.set("regions/fluid/patches/rotor/U/type", QStringLiteral("noSlip"));
        bool stops = false;
        for (const Issue &issue : solver->interpret(still).issues)
          stops = stops || (issue.severity == Issue::Severity::Error && issue.message.contains("Rotating Wall (MRF)"));
        EXPECT_EQ(stops, !esi);
      }
      // The free-surface inlet: the liquid's flow rate, its fraction between bounds
      if (name == QLatin1String("weirOverflow")) {
        EXPECT_EQ(entry(builder, "0.orig/U", {"boundaryField", "inlet"}, "type"), "variableHeightFlowRateInletVelocity");
        EXPECT_EQ(entry(builder, "0.orig/U", {"boundaryField", "inlet"}, "flowRate"), "75");
        EXPECT_EQ(entry(builder, "0.orig/U", {"boundaryField", "inlet"}, "alpha"), "alpha.water");
        EXPECT_EQ(entry(builder, "0.orig/alpha.water", {"boundaryField", "inlet"}, "type"), "variableHeightFlowRate");
        EXPECT_EQ(entry(builder, "0.orig/p_rgh", {"boundaryField", "outlet"}, "type"), "zeroGradient");
      }
      if (name == QLatin1String("mixingTank")) {
        EXPECT_TRUE(builder.find("constant/MRFProperties")) << name.toStdString();
        EXPECT_TRUE(builder.find("system/topoSetDict")) << name.toStdString();
      }
      if (qEnvironmentVariableIsSet("STORM_DUMP_EXAMPLE")) {
        QString error;
        writeDictionaries(qEnvironmentVariable("STORM_DUMP_EXAMPLE") + "/" + name + "-" + adapter->forkKey(), builder, &error);
      }
    }
  }
}

namespace {

struct Generated {
  DictBuilder builder;
  QList<Issue> issues;
};

Generated generate(const QString &solverId, const CaseSetup &setup, const IForkAdapter &adapter) {
  SolverRegistry registry;
  Generated generated;
  const auto solver = registry.createSolver(solverId, adapter);
  generated.issues = solver->generate(solver->interpret(setup), generated.builder);
  return generated;
}

QString firstError(const QList<Issue> &issues) {
  for (const Issue &issue : issues) {
    if (issue.severity == Issue::Severity::Error)
      return issue.message;
  }
  return {};
}

} // namespace

// A single fluid's non-Newtonian viscosity, its parameters the material's in dynamic
// units, written divided by the density: ESI's transportModel and <model>Coeffs, with
// nu0; Foundation's laminar generalisedNewtonian, its nu0 physicalProperties' nu
TEST(CaseSliceTest, ANonNewtonianFluidWritesItsModelOnBothForks) {
  const auto esiAdapter = esi();
  Generated power = generate("simpleFoam", powerLawPipe(), *esiAdapter);
  ASSERT_FALSE(hasErrors(power.issues)) << firstError(power.issues).toStdString();
  EXPECT_EQ(entry(power.builder, "constant/transportProperties", {}, "transportModel"), "powerLaw");
  EXPECT_EQ(entry(power.builder, "constant/transportProperties", {"powerLawCoeffs"}, "k"), "0.001");
  EXPECT_EQ(entry(power.builder, "constant/transportProperties", {"powerLawCoeffs"}, "n"), "0.5");
  EXPECT_EQ(entry(power.builder, "constant/transportProperties", {"powerLawCoeffs"}, "nuMin"), "1e-06");
  EXPECT_EQ(entry(power.builder, "constant/transportProperties", {"powerLawCoeffs"}, "nuMax"), "1");

  // Cross: OpenFOAM's exponent is 1 minus the power-law index
  Generated cross = generate("simpleFoam", powerLawPipe("CrossPowerLaw"), *esiAdapter);
  ASSERT_FALSE(hasErrors(cross.issues)) << firstError(cross.issues).toStdString();
  EXPECT_EQ(entry(cross.builder, "constant/transportProperties", {"CrossPowerLawCoeffs"}, "nu0"), "0.1");
  EXPECT_EQ(entry(cross.builder, "constant/transportProperties", {"CrossPowerLawCoeffs"}, "m"), "100");
  EXPECT_EQ(entry(cross.builder, "constant/transportProperties", {"CrossPowerLawCoeffs"}, "n"), "0.5");
  Generated carreau = generate("pimpleFoam", powerLawPipe("BirdCarreau"), *esiAdapter);
  ASSERT_FALSE(hasErrors(carreau.issues)) << firstError(carreau.issues).toStdString();
  EXPECT_EQ(entry(carreau.builder, "constant/transportProperties", {"BirdCarreauCoeffs"}, "k"), "100");
  EXPECT_EQ(entry(carreau.builder, "constant/transportProperties", {"BirdCarreauCoeffs"}, "nuInf"), "0");

  const auto foundationAdapter = foundation();
  Generated twelve = generate("simpleFoam", powerLawPipe("BirdCarreau"), *foundationAdapter);
  ASSERT_FALSE(hasErrors(twelve.issues)) << firstError(twelve.issues).toStdString();
  EXPECT_EQ(entry(twelve.builder, "constant/physicalProperties", {}, "viscosityModel"), "constant");
  EXPECT_EQ(entry(twelve.builder, "constant/physicalProperties", {}, "nu"), "0.1");
  EXPECT_EQ(entry(twelve.builder, "constant/momentumTransport", {"laminar"}, "model"), "generalisedNewtonian");
  EXPECT_EQ(entry(twelve.builder, "constant/momentumTransport", {"laminar"}, "viscosityModel"), "BirdCarreau");
  EXPECT_EQ(entry(twelve.builder, "constant/momentumTransport", {"laminar", "BirdCarreauCoeffs"}, "k"), "100");
  EXPECT_TRUE(entry(twelve.builder, "constant/momentumTransport", {"laminar", "BirdCarreauCoeffs"}, "nu0").isEmpty());

  // Foundation's is a laminar model; a parameter the model reads must be there
  CaseSetup turbulent = powerLawPipe();
  turbulent.values.set("regions/fluid/modules/turbulence/model", "kEpsilon");
  EXPECT_TRUE(firstError(generate("simpleFoam", turbulent, *foundationAdapter).issues).contains("laminar"));
  EXPECT_FALSE(hasErrors(generate("simpleFoam", turbulent, *esiAdapter).issues));
  CaseSetup incomplete = powerLawPipe("HerschelBulkley");
  EXPECT_TRUE(firstError(generate("simpleFoam", incomplete, *esiAdapter).issues).contains("yield stress"));
  incomplete.materials.first().properties.insert("tau0", 5);
  Generated bulkley = generate("simpleFoam", incomplete, *esiAdapter);
  ASSERT_FALSE(hasErrors(bulkley.issues)) << firstError(bulkley.issues).toStdString();
  EXPECT_EQ(entry(bulkley.builder, "constant/transportProperties", {"HerschelBulkleyCoeffs"}, "tau0"), "0.005");
  // icoFoam has no viscosity model to choose
  EXPECT_EQ(entry(generate("icoFoam", powerLawPipe(), *esiAdapter).builder, "constant/transportProperties", {}, "transportModel"), "");
}

// A VoF phase's own model on ESI; Foundation's phases stay Newtonian, as its VoF has no
// viscosity model per phase
TEST(CaseSliceTest, EachVoFPhaseHasItsOwnViscosityOnEsi) {
  CaseSetup setup = damBreak();
  setup.materials.append({"Melt", "incompressibleFluid",
                          QJsonObject{{"nu", 1e-3}, {"rho", 900}, {"K", 900}, {"n", 0.4}, {"etaMin", 1}, {"etaMax", 5000}}});
  setup.values.set("regions/fluid/phases/water/material", "Melt");
  setup.values.set("regions/fluid/phases/water/viscosity", "powerLaw");
  const auto esiAdapter = esi();
  Generated two = generate("interFoam", setup, *esiAdapter);
  ASSERT_FALSE(hasErrors(two.issues)) << firstError(two.issues).toStdString();
  EXPECT_EQ(entry(two.builder, "constant/transportProperties", {"water"}, "transportModel"), "powerLaw");
  EXPECT_EQ(entry(two.builder, "constant/transportProperties", {"water", "powerLawCoeffs"}, "k"), "1");
  EXPECT_EQ(entry(two.builder, "constant/transportProperties", {"water"}, "rho"), "900");
  EXPECT_EQ(entry(two.builder, "constant/transportProperties", {"air"}, "transportModel"), "Newtonian");

  const auto foundationAdapter = foundation();
  Generated twelve = generate("interFoam", setup, *foundationAdapter);
  ASSERT_FALSE(hasErrors(twelve.issues)) << firstError(twelve.issues).toStdString();
  EXPECT_EQ(entry(twelve.builder, "constant/physicalProperties.water", {}, "viscosityModel"), "constant");

  // A model without its parameters is refused
  setup.values.set("regions/fluid/phases/water/viscosity", "BirdCarreau");
  EXPECT_TRUE(firstError(generate("interFoam", setup, *esiAdapter).issues).contains("zero-shear viscosity"));
}

// p_rgh and pcorr are GAMG, which a large mesh needs; the momentum predictor stays off even
// for a melt (on, a coextrusion of melts ran away within three steps where off it did not)
TEST(CaseSliceTest, PressureIsGamgAndAViscousPhaseKeepsThePredictorOff) {
  const auto esiAdapter = esi();
  CaseSetup setup = damBreak();
  Generated water = generate("interFoam", setup, *esiAdapter);
  EXPECT_EQ(entry(water.builder, "system/fvSolution", {"PIMPLE"}, "momentumPredictor"), "no");
  EXPECT_EQ(entry(water.builder, "system/fvSolution", {"solvers", "p_rgh"}, "solver"), "GAMG");
  EXPECT_EQ(entry(water.builder, "system/fvSolution", {"solvers", "p_rgh"}, "smoother"), "GaussSeidel");
  EXPECT_EQ(entry(water.builder, "system/fvSolution", {"solvers", "\"pcorr.*\""}, "solver"), "GAMG");
  EXPECT_EQ(entry(water.builder, "system/fvSolution", {"solvers", "p_rghFinal"}, "relTol"), "0");

  // A melt of η0 2000 Pa s (ν 2.2 m²/s), Bird-Carreau
  setup.materials.append({"Melt", "incompressibleFluid",
                          QJsonObject{{"nu", 1e-3}, {"rho", 900}, {"eta0", 2000}, {"etaInf", 0}, {"lambda", 1}, {"n", 0.4}}});
  setup.values.set("regions/fluid/phases/water/material", "Melt");
  setup.values.set("regions/fluid/phases/water/viscosity", "BirdCarreau");
  Generated melt = generate("interFoam", setup, *esiAdapter);
  ASSERT_FALSE(hasErrors(melt.issues)) << firstError(melt.issues).toStdString();
  EXPECT_EQ(entry(melt.builder, "system/fvSolution", {"PIMPLE"}, "momentumPredictor"), "no");
  // The user's choice is written
  setup.values.set("regions/fluid/numerics/fvSolution/PIMPLE/momentumPredictor", true);
  EXPECT_EQ(entry(generate("interFoam", setup, *esiAdapter).builder, "system/fvSolution", {"PIMPLE"}, "momentumPredictor"), "yes");
}

namespace {

// The latest time directory of a case
QString latestTime(const QDir &dir) {
  QString latest;
  double newest = -1;
  for (const QString &entry : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    bool number = false;
    const double time = entry.toDouble(&number);
    if (number && time > newest) {
      newest = time;
      latest = entry;
    }
  }
  return latest;
}

// An ASCII field's internal values: a scalar's, or a vector's x component
QVector<double> internalValues(const QString &path, bool vector) {
  const QString text = QString::fromUtf8(readFile(path));
  const qsizetype at = text.indexOf(QStringLiteral("internalField"));
  const qsizetype open = text.indexOf(QLatin1Char('('), text.indexOf(QLatin1Char('\n'), at));
  const qsizetype close = text.indexOf(QStringLiteral("\n)"), open);
  QVector<double> values;
  if (at < 0 || open < 0 || close < 0)
    return values;
  const QStringList lines = text.mid(open + 1, close - open - 1).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
  for (QString line : lines) {
    line.remove(QLatin1Char('(')).remove(QLatin1Char(')'));
    const QStringList parts = line.simplified().split(QLatin1Char(' '));
    if (!parts.isEmpty() && !parts.first().isEmpty())
      values << parts.first().toDouble();
  }
  Q_UNUSED(vector);
  return values;
}

// The fully developed flow of a power-law fluid in a pipe (Bird, Stewart and Lightfoot;
// Chhabra and Richardson, Non-Newtonian Flow, §3): u(r) = U (3n+1)/(n+1) (1 − (r/R)^((n+1)/n)),
// and a wall shear stress τw = K ((3n+1)/(4n) 8U/D)ⁿ, so a pressure gradient 2τw/R. The
// wedge's cells are 100 along x and 30 out from the axis, numbered along x first
void checkPowerLawPipe(const QDir &dir) {
  const QString time = latestTime(dir);
  ASSERT_FALSE(time.isEmpty());
  ASSERT_NE(time, QStringLiteral("0")) << "simpleFoam wrote no solution";
  const QVector<double> u = internalValues(dir.filePath(time + "/U"), true);
  const QVector<double> p = internalValues(dir.filePath(time + "/p"), false);
  constexpr int axial = 100;
  constexpr int radial = 30;
  ASSERT_EQ(u.size(), axial * radial) << time.toStdString();
  ASSERT_EQ(p.size(), axial * radial);
  const double n = kPipeN;
  const double umax = kPipeSpeed * (3 * n + 1) / (n + 1);
  double worst = 0;
  // Developed from about one diameter on: the cells between 120 and 180 mm
  for (int i = 60; i < 90; ++i) {
    for (int j = 0; j < radial; ++j) {
      const double r = (j + 0.5) / radial;
      const double exact = umax * (1 - std::pow(r, (n + 1) / n));
      worst = std::max(worst, std::abs(u[i + axial * j] - exact) / umax);
    }
  }
  EXPECT_LT(worst, 0.01) << "largest difference from the exact profile, as a fraction of its peak";
  // The pressure gradient (kinematic) between x = 100 and 180 mm, at mid-radius
  const double tauW = kPipeK * std::pow((3 * n + 1) / (4 * n) * 8 * kPipeSpeed / (2 * kPipeRadius), n);
  const double exactGradient = 2 * tauW / kPipeRadius / kPipeRho;
  const int j = radial / 2;
  const double gradient = (p[50 + axial * j] - p[90 + axial * j]) / (0.08);
  EXPECT_NEAR(gradient / exactGradient, 1, 0.01) << "gradient " << gradient << ", exact " << exactGradient;
  std::cout << "[ power law in a pipe ] " << time.toStdString() << " iterations; largest difference "
            << worst * 100 << "% of the peak; pressure gradient " << gradient << " m/s², exact " << exactGradient << "\n";
}

} // namespace

// The power-law benchmark with the real simpleFoam: the profile and pressure gradient of
// the fully developed flow against the exact ones, on ESI and on Foundation 12
TEST(CaseSliceInstallTest, PowerLawFlowInAPipeOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runCase(bashrc, FoamEnvironment::Variant::Esi, "simpleFoam", powerLawPipe(), STORM_TEST_BENCHMARKS_DIR "/powerLawPipe", "system/controlDict",
          {}, {}, checkPowerLawPipe);
}

TEST(CaseSliceInstallTest, PowerLawFlowInAPipeOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "simpleFoam", powerLawPipe(), STORM_TEST_BENCHMARKS_DIR "/powerLawPipe",
          "system/controlDict", {}, {}, checkPowerLawPipe);
}

namespace {

void addHeatSource(CaseSetup &setup, int region, const QString &name, const QJsonObject &params) {
  RegionScope &scope = setup.tree.regions[region];
  scope.collections["addons.heatSource"] << name;
  for (auto it = params.begin(); it != params.end(); ++it)
    setup.values.set(QStringLiteral("regions/%1/addons.heatSource/%2/%3").arg(scope.name, name, it.key()), it.value());
}

QJsonObject boxSelector(const QJsonArray &min, const QJsonArray &max) { return {{"type", "box"}, {"min", min}, {"max", max}}; }

} // namespace

// A heat source: fvOptions' scalarSemiImplicitSource on h, or Foundation's heatSource, by
// its whole power or by its volume, in the region or in a zone of it
TEST(CaseSliceTest, AHeatSourceIsWrittenForEachFork) {
  SolverRegistry registry;
  for (const auto &adapter : {esi(), foundation()}) {
    const bool onEsi = adapter->forkKey() == QLatin1String("esi");
    SCOPED_TRACE(adapter->forkKey().toStdString());
    const auto solver = registry.createSolver("buoyantSimpleFoam", *adapter);
    CaseSetup setup = buoyantCavity();
    addHeatSource(setup, 0, "people", {{"Q", 50}});
    addHeatSource(setup, 0, "lamp", {{"mode", "specific"}, {"q", 2000}, {"where", "zone"}, {"selector", boxSelector({0, 0, 0}, {0.01, 1, 0.1})}});
    addHeatSource(setup, 0, "coil", {{"Q", -5}, {"where", "zone"}, {"cellZone", "coils"}});
    const EffectiveCase effective = solver->interpret(setup);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(effective, builder);
    ASSERT_TRUE(errorsOf(issues).isEmpty()) << errorsOf(issues).join('\n').toStdString();
    const QString file = onEsi ? "constant/fvOptions" : "constant/fvModels";
    if (onEsi) {
      EXPECT_EQ(entry(builder, file, {"people"}, "type"), "scalarSemiImplicitSource");
      EXPECT_EQ(entry(builder, file, {"people"}, "selectionMode"), "all");
      EXPECT_EQ(entry(builder, file, {"people"}, "volumeMode"), "absolute");
      EXPECT_EQ(entry(builder, file, {"people", "sources"}, "h"), "(50 0)");
      EXPECT_EQ(entry(builder, file, {"lamp"}, "selectionMode"), "cellZone");
      EXPECT_EQ(entry(builder, file, {"lamp"}, "volumeMode"), "specific");
      EXPECT_EQ(entry(builder, file, {"lamp", "sources"}, "h"), "(2000 0)");
      EXPECT_EQ(entry(builder, file, {"coil", "sources"}, "h"), "(-5 0)");
    } else {
      EXPECT_EQ(entry(builder, file, {"people"}, "type"), "heatSource");
      EXPECT_EQ(entry(builder, file, {"people"}, "select"), "all");
      EXPECT_EQ(entry(builder, file, {"people"}, "Q"), "50");
      EXPECT_TRUE(entry(builder, file, {"people"}, "q").isEmpty());
      EXPECT_EQ(entry(builder, file, {"lamp"}, "q"), "2000");
      EXPECT_TRUE(entry(builder, file, {"lamp"}, "Q").isEmpty());
    }
    EXPECT_TRUE(entry(builder, file, {"people"}, "cellZone").isEmpty());
    EXPECT_EQ(entry(builder, file, {"coil"}, "cellZone"), "coils");
    // The zone made from a shape is topoSet's
    EXPECT_TRUE(builder.contains("system/topoSetDict"));
    EXPECT_TRUE(text(builder, "system/topoSetDict").contains(entry(builder, file, {"lamp"}, "cellZone")));
  }
}

// In a solid of a multi-region case the source is the region's own file, and its zone is
// made in the region's mesh, after the whole mesh is split
TEST(CaseSliceTest, ASolidsHeatSourceAndItsZoneAreTheRegions) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto solver = registry.createSolver("chtMultiRegionSimpleFoam", *adapter);
  CaseSetup setup = heatedPipe();
  addHeatSource(setup, 1, "core", {{"Q", 100}, {"where", "zone"}, {"selector", boxSelector({0, 0, 0}, {1, 1, 1})}});
  const EffectiveCase effective = solver->interpret(setup);
  DictBuilder builder;
  const QList<Issue> issues = solver->generate(effective, builder);
  ASSERT_TRUE(errorsOf(issues).isEmpty()) << errorsOf(issues).join('\n').toStdString();
  EXPECT_EQ(entry(builder, "constant/solid/fvOptions", {"core", "sources"}, "h"), "(100 0)");
  EXPECT_FALSE(builder.contains("constant/fluid/fvOptions"));
  EXPECT_TRUE(builder.contains("system/solid/topoSetDict"));
  EXPECT_FALSE(builder.contains("system/topoSetDict"));
  QStringList commands;
  for (const Command &command : solver->runSteps(effective))
    commands << command.program + ' ' + command.arguments.join(' ');
  const int split = commands.indexOf(QRegularExpression("^splitMeshRegions.*"));
  const int zones = commands.indexOf(QRegularExpression("^topoSet -region solid$"));
  EXPECT_GE(split, 0) << commands.join('\n').toStdString();
  EXPECT_GT(zones, split) << commands.join('\n').toStdString();

  // A part of the region without a zone or a shape is refused; laplacianFoam has no source
  setup.values.remove("regions/solid/addons.heatSource/core/selector");
  EXPECT_FALSE(errorsOf(solver->interpret(setup).issues).isEmpty());
}

namespace {

// A closed room of air, 10 x 5 x 10 m, every wall adiabatic
CaseSetup adiabaticRoom() {
  CaseSetup setup = hotRoom("laminar");
  for (const char *patch : {"floor", "ceiling"})
    setup.values.remove(QStringLiteral("regions/fluid/patches/%1/T/type").arg(patch));
  setup.values.set("regions/fluid/initialFields/T", 300);
  setup.values.set("case/write/writeFormat", "ascii");
  setup.values.set("case/write/writePrecision", 12);
  // At 1 s steps the uniform start's settling alone warms the mean by 0.1 to 0.2 K
  setup.values.set("case/time/deltaT", 0.1);
  return setup;
}

double meanOf(const QString &path) {
  const QVector<double> values = internalValues(path, false);
  double sum = 0;
  for (const double value : values)
    sum += value;
  return values.isEmpty() ? 0 : sum / values.size();
}

// The room's air takes up the power it is given: at constant volume its temperature rises
// by P t / (m cv), with the whole power given to the region or to a box of it alike
void runHeatSources(const QString &bashrc, FoamEnvironment::Variant variant) {
  const bool esi = variant == FoamEnvironment::Variant::Esi;
  const QString tutorial = esi ? "heatTransfer/buoyantPimpleFoam/hotRoom" : "fluid/hotRoom";
  const double gas = 8314.46 / 28.96;
  const double mass = 1e5 / (gas * 300) * 500;
  const double expected = 50000.0 * 4 / (mass * (1004.4 - gas));
  const auto check = [&](const QDir &dir) {
    const double rise = meanOf(dir.filePath("4/T")) - 300;
    std::cout << "  mean T rise " << rise << " K, exact " << expected << " K\n";
    EXPECT_NEAR(rise, expected, 0.03 * expected);
  };
  const QList<QJsonObject> sources = {{{"Q", 50000}},
                                      {{"mode", "specific"}, {"q", 100}},
                                      {{"Q", 50000}, {"where", "zone"}, {"selector", boxSelector({2, 0, 2}, {8, 5, 8})}}};
  for (const QJsonObject &source : sources) {
    CaseSetup setup = adiabaticRoom();
    addHeatSource(setup, 0, "heater", source);
    runCase(bashrc, variant, "buoyantPimpleFoam", setup, tutorial, "4/T", {}, {}, check);
  }
}

} // namespace

TEST(CaseSliceInstallTest, HeatSourcesHeatTheAirOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runHeatSources(bashrc, FoamEnvironment::Variant::Esi);
}

TEST(CaseSliceInstallTest, HeatSourcesHeatTheAirOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runHeatSources(bashrc, FoamEnvironment::Variant::Foundation);
}

// A steel block under still air, heated in half of it (a zone made in the solid's mesh
// after the split): nearly all the heat stays in the steel over two seconds
TEST(CaseSliceInstallTest, AHeatSourceInASolidOfAMultiRegionCaseHeatsItOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  QTemporaryDir mesh;
  QDir(mesh.path()).mkpath("system");
  QFile dict(mesh.filePath("system/blockMeshDict"));
  ASSERT_TRUE(dict.open(QIODevice::WriteOnly));
  dict.write(R"(FoamFile { version 2.0; format ascii; class dictionary; object blockMeshDict; }
scale 0.01;
vertices ((0 0 0) (10 0 0) (10 10 0) (0 10 0) (0 0 2) (10 0 2) (10 10 2) (0 10 2) (0 0 10) (10 0 10) (10 10 10) (0 10 10));
blocks (hex (0 1 2 3 4 5 6 7) solid (10 10 4) simpleGrading (1 1 1)
        hex (4 5 6 7 8 9 10 11) fluid (10 10 10) simpleGrading (1 1 1));
boundary
(
    outerWall { type wall; faces ((0 3 2 1) (0 1 5 4) (1 2 6 5) (2 3 7 6) (3 0 4 7)); }
    box { type wall; faces ((8 9 10 11) (4 5 9 8) (5 6 10 9) (6 7 11 10) (7 4 8 11)); }
);
)");
  dict.close();
  CaseSetup setup = heatedPipe();
  setup.tree.regions[0].patches = {"box", "fluid_to_solid"};
  setRole(setup, "fluid", "box", "wall");
  for (const char *region : {"fluid", "solid"})
    setup.values.set(QStringLiteral("regions/%1/initialFields/T").arg(region), 300);
  setup.values.set("regions/fluid/modules/turbulence/model", "laminar");
  addHeatSource(setup, 1, "core", {{"Q", 1000}, {"where", "zone"}, {"selector", boxSelector({0, 0, 0}, {0.05, 0.1, 0.02})}});
  setup.values.set("case/time/deltaT", 0.01);
  setup.values.set("case/time/endTime", 2);
  setup.values.set("case/time/writeInterval", 2);
  setup.values.set("case/write/writeFormat", "ascii");
  setup.values.set("case/write/writePrecision", 12);
  SolverRegistry registry;
  const QJsonObject steel = registry.catalog().material("Steel", "solid").value("properties").toObject();
  const double expected = 1000.0 * 2 / (steel.value("rho").toDouble() * steel.value("Cp").toDouble() * 0.1 * 0.1 * 0.02);
  runCase(bashrc, FoamEnvironment::Variant::Esi, "chtMultiRegionFoam", setup, mesh.path(), "2/solid/T", {}, {}, [&](const QDir &dir) {
    const double rise = meanOf(dir.filePath("2/solid/T")) - 300;
    std::cout << "  mean T rise " << rise << " K, exact " << expected << " K\n";
    EXPECT_NEAR(rise, expected, 0.02 * expected);
    // Heated in its half at x < 0.05, so not evenly
    const QVector<double> values = internalValues(dir.filePath("2/solid/T"), false);
    EXPECT_GT(*std::max_element(values.cbegin(), values.cend()), 300 + 1.5 * expected);
  });
}
