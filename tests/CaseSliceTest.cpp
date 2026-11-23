#include "FakeFoamInstall.h"
#include "SolverCases.h"

#include "cfdengine/CaseWriter.h"
#include "cfdengine/DictRenderer.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/solvers/SolverRegistry.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QTemporaryDir>

#include <gtest/gtest.h>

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
  EXPECT_EQ(builder.paths(), sorted({"0/U", "0/p_rgh", "0/alpha.water", "constant/g", "constant/transportProperties",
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
  EXPECT_EQ(entry(builder, "0/U", {"boundaryField", "atmosphere"}, "type"), QStringLiteral("pressureInletOutletVelocity"));
  EXPECT_EQ(entry(builder, "0/U", {"boundaryField", "leftWall"}, "type"), QStringLiteral("noSlip"));
  EXPECT_EQ(entry(builder, "0/p_rgh", {"boundaryField", "atmosphere"}, "type"), QStringLiteral("prghTotalPressure"));
  EXPECT_EQ(entry(builder, "0/p_rgh", {"boundaryField", "lowerWall"}, "type"), QStringLiteral("fixedFluxPressure"));
  EXPECT_EQ(entry(builder, "0/p_rgh", {}, "dimensions"), QStringLiteral("[1 -1 -2 0 0 0 0]"));
  EXPECT_EQ(entry(builder, "0/alpha.water", {"boundaryField", "atmosphere"}, "type"), QStringLiteral("inletOutlet"));
  EXPECT_EQ(entry(builder, "0/alpha.water", {"boundaryField", "atmosphere"}, "inletValue"), QStringLiteral("uniform 0"));
  EXPECT_EQ(entry(builder, "0/alpha.water", {"boundaryField", "defaultFaces"}, "type"), QStringLiteral("empty"));
  EXPECT_TRUE(text(builder, "system/setFieldsDict")
                  .contains("defaultFieldValues\n(\n    volScalarFieldValue alpha.water 0\n);\n\nregions\n(\n    boxToCell\n    {\n"
                            "        box             (0 0 -1) (0.1461 0.292 1);\n        fieldValues\n        (\n"
                            "            volScalarFieldValue alpha.water 1\n        );\n    }\n);"))
      << text(builder, "system/setFieldsDict").toStdString();
  QList<Command> steps = inter->runSteps(effective);
  // Each patch's type first (StepPipelineTest.PatchTypesFollowTheRoles)
  steps.removeIf([](const Command &command) { return command.program == QLatin1String("foamDictionary"); });
  EXPECT_EQ(steps, (QList<Command>{{"setFields", {}, {}, false}, {"interFoam", {}, {}, false}}));

  // Foundation 12: as incompressibleVoF/damBreakLaminar has it
  const auto onFoundation = foundation();
  const auto vof = registry.createSolver("interFoam", *onFoundation);
  DictBuilder foundationFiles;
  ASSERT_FALSE(hasErrors(vof->generate(vof->interpret(damBreak()), foundationFiles)));
  EXPECT_EQ(foundationFiles.paths(), sorted({"0/U", "0/p_rgh", "0/alpha.water", "constant/g", "constant/phaseProperties",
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

TEST(CaseSliceTest, ConjugateHeatTransferHasItsStructureAndWritesNothingYet) {
  SolverRegistry registry;
  const auto onEsi = esi();
  const auto cht = registry.createSolver("chtMultiRegionSimpleFoam", *onEsi);
  const EffectiveCase effective = cht->interpret(heatedPipe());

  // Nothing partial is written: the compressible physics is not implemented yet
  DictBuilder written;
  const QList<Issue> issues = cht->generate(effective, written);
  EXPECT_TRUE(written.isEmpty());
  EXPECT_TRUE(std::any_of(issues.cbegin(), issues.cend(),
                          [](const Issue &issue) { return issue.message.startsWith("not implemented yet: "); }));

  // What it would write so far, which is only looked at
  DictBuilder preview;
  cht->preview(effective, preview);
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

  // Foundation names the regions' solvers in controlDict, and couples T its own way
  const auto onFoundation = foundation();
  const auto multiRun = registry.createSolver("chtMultiRegionSimpleFoam", *onFoundation);
  DictBuilder foundationPreview;
  multiRun->preview(multiRun->interpret(heatedPipe()), foundationPreview);
  EXPECT_FALSE(foundationPreview.contains("constant/regionProperties"));
  EXPECT_EQ(entry(foundationPreview, "system/controlDict", {}, "application"), QStringLiteral("foamMultiRun"));
  EXPECT_EQ(entry(foundationPreview, "system/controlDict", {"regionSolvers"}, "solid"), QStringLiteral("solid"));
  EXPECT_EQ(entry(foundationPreview, "0/fluid/T", {"boundaryField", "fluid_to_solid"}, "type"), QStringLiteral("coupledTemperature"));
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
void runCase(const QString &bashrc, FoamEnvironment::Variant variant, const QString &solverId, const CaseSetup &setup,
             const QString &tutorial, const QString &expected) {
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
  const QString blockMeshDict = QDir(environment.root()).filePath("tutorials/" + tutorial + "/system/blockMeshDict");
  ASSERT_TRUE(QFile::copy(blockMeshDict, dir.filePath("system/blockMeshDict"))) << blockMeshDict.toStdString();

  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  QList<Command> steps = {{"blockMesh", {}, {}, false}};
  steps += solver->runSteps(effective);
  for (const Command &step : steps) {
    ASSERT_TRUE(runner.run(step.program, step.arguments, dir.path()));
    ASSERT_TRUE(pumpUntil([&] { return !runner.isRunning(); }, 300000));
    ASSERT_EQ(runner.state(), FoamJobRunner::State::Completed)
        << step.program.toStdString() << ": " << readFile(runner.logFilePath()).right(2000).toStdString();
  }
  EXPECT_TRUE(QFile::exists(dir.filePath(expected))) << expected.toStdString();
  // What the monitors wrote
  if (solverId == QLatin1String("simpleFoam")) {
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

CaseSetup shortDamBreak() {
  CaseSetup setup = damBreak();
  setup.values.set("case/time/endTime", 0.005);
  setup.values.set("case/time/writeInterval", 0.005);
  return setup;
}

} // namespace

// Set RYUJIN_TEST_BASHRC to an installed ESI OpenFOAM's etc/bashrc to run this
TEST(CaseSliceInstallTest, TheSlicesRunOnEsi) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_BASHRC is not set";
  runCase(bashrc, FoamEnvironment::Variant::Esi, "simpleFoam", shortScalarRun(), "incompressible/simpleFoam/pitzDaily", "5/s");
  runCase(bashrc, FoamEnvironment::Variant::Esi, "interFoam", shortDamBreak(), "multiphase/interFoam/laminar/damBreak/damBreak",
          "0.005/alpha.water");
}

// The transient incompressible solvers: icoFoam on its cavity, pisoFoam and pimpleFoam
// on pitzDaily, each written as the fork has it
TEST(CaseSliceInstallTest, TransientIncompressibleSolversRunOnEsi) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_BASHRC is not set";
  runCase(bashrc, FoamEnvironment::Variant::Esi, "icoFoam", cavity(), "incompressible/icoFoam/cavity/cavity", "0.025/U");
  runCase(bashrc, FoamEnvironment::Variant::Esi, "pisoFoam", shortTransientPitzDaily(), "incompressible/pisoFoam/LES/pitzDaily",
          "5e-05/U");
  runCase(bashrc, FoamEnvironment::Variant::Esi, "pimpleFoam", shortTransientPitzDaily(), "incompressible/pimpleFoam/RAS/pitzDaily",
          "5e-05/U");
}

// Set RYUJIN_TEST_FOUNDATION_BASHRC to run this: each is foamRun's incompressibleFluid
TEST(CaseSliceInstallTest, TransientIncompressibleSolversRunOnFoundation) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_FOUNDATION_BASHRC is not set";
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "icoFoam", cavity(), "incompressibleFluid/cavity", "0.025/U");
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "pisoFoam", shortTransientPitzDaily(), "incompressibleFluid/pitzDailySteady",
          "5e-05/U");
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "pimpleFoam", shortTransientPitzDaily(),
          "incompressibleFluid/pitzDailySteady", "5e-05/U");
}

// Set RYUJIN_TEST_FOUNDATION_BASHRC to an installed Foundation OpenFOAM (11 or later)'s
// etc/bashrc to run this
TEST(CaseSliceInstallTest, TheSlicesRunOnFoundation) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_FOUNDATION_BASHRC is not set";
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "simpleFoam", shortScalarRun(), "incompressibleFluid/pitzDailySteady", "5/s");
  runCase(bashrc, FoamEnvironment::Variant::Foundation, "interFoam", shortDamBreak(), "incompressibleVoF/damBreakLaminar",
          "0.005/alpha.water");
}
