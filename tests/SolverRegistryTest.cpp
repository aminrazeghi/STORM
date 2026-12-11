#include "FakeFoamInstall.h"
#include "SolverCases.h"

#include "cfdengine/ResidualHistory.h"
#include "cfdengine/CaseWriter.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/solvers/ForkAdapter.h"
#include "cfdengine/solvers/SolverRegistry.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <gtest/gtest.h>

using namespace cases;

namespace {

// From solver-tags.md §2.1 and §2.2: domain, compressibility, speed, time, phases,
// energy, gravity, turbulence, rheology, regions; "" where the table has "—"
struct ExpectedTags {
  const char *id;
  const char *tags[10];
};
const ExpectedTags kTable[] = {
    {"icoFoam", {"fluid", "incompressible", "", "transient", "single-phase", "isothermal", "no-gravity", "laminar", "newtonian", "single-region"}},
    {"simpleFoam", {"fluid", "incompressible", "", "steady", "single-phase", "isothermal", "no-gravity", "laminar,rans", "newtonian,non-newtonian", "single-region"}},
    {"pisoFoam", {"fluid", "incompressible", "", "transient", "single-phase", "isothermal", "no-gravity", "laminar,rans,les", "newtonian,non-newtonian", "single-region"}},
    {"pimpleFoam", {"fluid", "incompressible", "", "transient", "single-phase", "isothermal", "no-gravity", "laminar,rans,les", "newtonian,non-newtonian", "single-region"}},
    {"buoyantSimpleFoam", {"fluid", "compressible", "low-mach", "steady", "single-phase", "heat-transfer", "buoyant", "laminar,rans", "newtonian", "single-region"}},
    {"buoyantPimpleFoam", {"fluid", "compressible", "low-mach", "transient", "single-phase", "heat-transfer", "buoyant", "laminar,rans,les", "newtonian", "single-region"}},
    {"rhoSimpleFoam", {"fluid", "compressible", "subsonic,transonic", "steady", "single-phase", "heat-transfer", "no-gravity", "laminar,rans", "newtonian", "single-region"}},
    {"rhoPimpleFoam", {"fluid", "compressible", "subsonic,transonic", "transient", "single-phase", "heat-transfer", "no-gravity", "laminar,rans,les", "newtonian", "single-region"}},
    {"chtMultiRegionSimpleFoam", {"fluid,solid", "compressible", "low-mach", "steady", "single-phase", "heat-transfer", "buoyant", "laminar,rans", "newtonian", "multi-region"}},
    {"chtMultiRegionFoam", {"fluid,solid", "compressible", "low-mach", "transient", "single-phase", "heat-transfer", "buoyant", "laminar,rans,les", "newtonian", "multi-region"}},
    {"laplacianFoam", {"solid", "", "", "transient", "", "heat-transfer", "", "", "", "single-region"}},
    {"rhoCentralFoam", {"fluid", "compressible", "transonic,supersonic", "transient", "single-phase", "heat-transfer", "no-gravity", "laminar,rans,les", "newtonian", "single-region"}},
    {"interFoam", {"fluid", "incompressible", "", "transient", "vof", "isothermal", "buoyant", "laminar,rans,les", "newtonian", "single-region"}},
    {"multiphaseInterFoam", {"fluid", "incompressible", "", "transient", "vof-multi", "isothermal", "buoyant", "laminar,rans,les", "newtonian", "single-region"}},
    {"compressibleInterFoam", {"fluid", "compressible", "low-mach", "transient", "vof", "heat-transfer", "buoyant", "laminar,rans,les", "newtonian", "single-region"}},
    {"driftFluxFoam", {"fluid", "incompressible", "", "transient", "drift-flux", "isothermal", "buoyant", "laminar,rans", "non-newtonian", "single-region"}},
    {"multiphaseEulerFoam", {"fluid", "compressible", "low-mach", "transient", "euler-euler", "heat-transfer", "buoyant", "laminar,rans,les", "newtonian", "single-region"}},
    {"potentialFoam", {"fluid", "incompressible", "", "", "single-phase", "isothermal", "no-gravity", "", "", "single-region"}},
};
const char *const kFacetOrder[10] = {"domain", "compressibility", "speed", "time", "phases",
                                     "energy", "gravity", "turbulence", "rheology", "regions"};

} // namespace

TEST(SolverRegistryTest, LoadingReportsEveryError) {
  SolverRegistry registry;
  const bool loaded = registry.load(R"({
    "version": "1",
    "facets": [ { "id": "time", "label": "Time", "type": "single", "values": ["steady", "transient"] },
                { "id": "role", "label": "Role", "type": "single", "values": ["main", "init"] },
                { "id": "tier", "label": "Tier", "type": "single", "values": ["tier-1", "tier-2"] } ],
    "blueprints": { "flow": { "regions": [ { "type": "fluid", "min": 1, "max": 1, "modules": ["incompressibleFlow", "warpDrive"] } ],
                              "layout": "singleRegion" } },
    "solvers": [
      { "id": "a", "displayName": "A", "family": "segregated", "blueprintRef": "flow",
        "tags": { "time": ["sometimes"] }, "executable": { "esi": { "cmd": "a" } }, "role": "main", "tier": 1, "hidden": false },
      { "id": "b", "displayName": "B", "family": "segregated",
        "blueprint": { "regions": [ { "type": "fluid", "min": 1, "max": 1, "modules": ["turbulence"] } ], "layout": "singleRegion" },
        "tags": { "colour": ["red"] }, "executable": { "esi": { "cmd": "b" }, "foundation": { "cmd": "foamRun" } },
        "role": "main", "tier": 1, "hidden": false }
    ] })");
  EXPECT_FALSE(loaded);
  const QStringList errors = registry.errors();
  ASSERT_EQ(errors.size(), 4) << errors.join('\n').toStdString();
  EXPECT_TRUE(errors[0].contains("unknown module \"warpDrive\""));
  EXPECT_TRUE(errors[1].contains("unknown time tag \"sometimes\""));
  EXPECT_TRUE(errors[2].contains("no foundation executable"));
  EXPECT_TRUE(errors[3].contains("unknown facet \"colour\""));
}

TEST(SolverRegistryTest, OnlyATransientSolverHasATimeStep) {
  SolverRegistry registry;
  EXPECT_FALSE(registry.load(R"({
    "version": "1",
    "facets": [ { "id": "time", "label": "Time", "type": "single", "values": ["steady", "transient"] },
                { "id": "role", "label": "Role", "type": "single", "values": ["main", "init"] },
                { "id": "tier", "label": "Tier", "type": "single", "values": ["tier-1", "tier-2"] } ],
    "blueprints": { "flow": { "regions": [ { "type": "fluid", "min": 1, "max": 1, "modules": ["incompressibleFlow"] } ],
                              "layout": "singleRegion" } },
    "solvers": [
      { "id": "steadyOne", "displayName": "S", "family": "segregated", "blueprintRef": "flow",
        "tags": { "time": ["steady"] }, "executable": { "esi": { "cmd": "s" }, "foundation": { "cmd": "foamRun" } },
        "timeStep": "fixed", "role": "main", "tier": 1, "hidden": false },
      { "id": "transientOne", "displayName": "T", "family": "segregated", "blueprintRef": "flow",
        "tags": { "time": ["transient"] }, "executable": { "esi": { "cmd": "t" }, "foundation": { "cmd": "foamRun" } },
        "timeStep": "fixed", "role": "main", "tier": 1, "hidden": false }
    ] })"));
  ASSERT_EQ(registry.errors().size(), 1) << registry.errors().join('\n').toStdString();
  EXPECT_TRUE(registry.errors().first().contains("steadyOne")) << registry.errors().first().toStdString();
  EXPECT_TRUE(registry.errors().first().contains("not transient"));
}

TEST(SolverRegistryTest, TagsAreThoseOfTheTables) {
  SolverRegistry registry;
  ASSERT_EQ(registry.definitions().size(), int(std::size(kTable)));
  for (const ExpectedTags &expected : kTable) {
    const SolverDefinition *definition = registry.definition(QString::fromLatin1(expected.id));
    ASSERT_NE(definition, nullptr) << expected.id;
    for (int facet = 0; facet < 10; ++facet) {
      const QString text = QString::fromLatin1(expected.tags[facet]);
      const QStringList tags = text.isEmpty() ? QStringList() : text.split(QLatin1Char(','));
      EXPECT_EQ(definition->tags.value(QString::fromLatin1(kFacetOrder[facet])), tags)
          << expected.id << " " << kFacetOrder[facet];
    }
  }
  // ◐ and the roles and tiers of §2.2, and note 1: icoFoam and pisoFoam offered too
  EXPECT_EQ(registry.definition("rhoSimpleFoam")->limited.value("rheology"), QStringList{"non-newtonian"});
  EXPECT_EQ(registry.definition("multiphaseInterFoam")->limited.value("rheology"), QStringList{"non-newtonian"});
  // A phase's own viscosity model: ESI's VoF only (note 3)
  EXPECT_EQ(registry.definition("interFoam")->limited.value("rheology"), QStringList{"non-newtonian"});
  EXPECT_EQ(registry.definition("potentialFoam")->role, QStringLiteral("init"));
  // icoFoam and pisoFoam are offered like pimpleFoam
  EXPECT_FALSE(registry.definition("pisoFoam")->hidden);
  EXPECT_FALSE(registry.definition("icoFoam")->hidden);
  EXPECT_FALSE(registry.definition("pimpleFoam")->hidden);
  EXPECT_EQ(registry.definition("icoFoam")->timeStep, QStringLiteral("fixed"));
  EXPECT_EQ(registry.definition("pisoFoam")->timeStep, QStringLiteral("fixed"));
  EXPECT_EQ(registry.definition("pimpleFoam")->timeStep, QStringLiteral("adjustable"));
  // Transient solvers that do not say so adjust it, as they did; steady ones have none
  EXPECT_TRUE(registry.definition("interFoam")->adjustableTimeStep());
  EXPECT_FALSE(registry.definition("simpleFoam")->adjustableTimeStep());
  EXPECT_EQ(registry.definition("laplacianFoam")->tier, 2);
  EXPECT_EQ(registry.definition("interFoam")->tier, 1);
}

TEST(SolverRegistryTest, FacetQueriesNarrowTheSolvers) {
  SolverRegistry registry;
  EXPECT_TRUE(registry.matchingSolvers({{"time", "steady"}, {"phases", "vof"}}).isEmpty());
  EXPECT_EQ(registry.availableTagValues("time", {{"phases", "vof"}}), QStringList{"transient"});
  EXPECT_EQ(registry.resolveSolver({{"compressibility", "incompressible"}, {"time", "steady"}, {"phases", "single-phase"}}),
            (QVariantMap{{"solver", "simpleFoam"}}));
  // Turbulence does not pick a solver: the transient ones are all suggested
  EXPECT_EQ(registry.resolveSolver({{"compressibility", "incompressible"}, {"time", "transient"},
                                    {"phases", "single-phase"}, {"turbulence", "les"}})
                .value("candidates").toStringList(),
            (QStringList{"icoFoam", "pisoFoam", "pimpleFoam"}));
  // but they are offered only with what they support: icoFoam is laminar
  EXPECT_EQ(registry.matchingSolvers({{"compressibility", "incompressible"}, {"time", "transient"},
                                      {"phases", "single-phase"}, {"turbulence", "les"}}),
            (QStringList{"pisoFoam", "pimpleFoam"}));
  EXPECT_EQ(registry.resolveSolver({{"compressibility", "compressible"}, {"time", "steady"}})
                .value("candidates").toStringList(),
            (QStringList{"buoyantSimpleFoam", "rhoSimpleFoam", "chtMultiRegionSimpleFoam"}));
}

TEST(SolverRegistryTest, HiddenAndInitSolversAreLeftOutUnlessAskedFor) {
  SolverRegistry registry;
  const QVariantMap incompressible{{"compressibility", "incompressible"}, {"phases", "single-phase"}};
  EXPECT_EQ(registry.matchingSolvers(incompressible), (QStringList{"icoFoam", "simpleFoam", "pisoFoam", "pimpleFoam"}));
  EXPECT_EQ(registry.matchingSolvers(incompressible, true), (QStringList{"icoFoam", "simpleFoam", "pisoFoam", "pimpleFoam"}));
  EXPECT_TRUE(registry.matchingSolvers(incompressible, false, true).contains("potentialFoam"));
}

TEST(SolverRegistryTest, LimitedTagsCountOnlyWhereTheForkHasThem) {
  SolverRegistry registry;
  const QVariantMap nonNewtonian{{"compressibility", "compressible"}, {"time", "steady"}, {"rheology", "non-newtonian"}};
  EXPECT_TRUE(registry.matchingSolvers(nonNewtonian).isEmpty());
  const auto adapter = esi();
  registry.setForkAdapter(adapter.get());
  EXPECT_EQ(registry.matchingSolvers(nonNewtonian), (QStringList{"buoyantSimpleFoam", "rhoSimpleFoam"}));
  // Older than the release it was checked in
  const auto old = IForkAdapter::create(FoamEnvironment::Variant::Esi, QVersionNumber(2212));
  registry.setForkAdapter(old.get());
  EXPECT_TRUE(registry.matchingSolvers(nonNewtonian).isEmpty());
}

TEST(SolverRegistryTest, EachForkRunsTheTierOneSolversItsWay) {
  SolverRegistry registry;
  const auto esiAdapter = esi();
  const auto foundationAdapter = foundation();
  const QMap<QString, QPair<QString, QString>> expected = {
      // ESI program, Foundation command line
      {"icoFoam", {"icoFoam", "foamRun -solver incompressibleFluid"}},
      {"simpleFoam", {"simpleFoam", "foamRun -solver incompressibleFluid"}},
      {"pisoFoam", {"pisoFoam", "foamRun -solver incompressibleFluid"}},
      {"pimpleFoam", {"pimpleFoam", "foamRun -solver incompressibleFluid"}},
      {"buoyantSimpleFoam", {"buoyantSimpleFoam", "foamRun -solver fluid"}},
      {"buoyantPimpleFoam", {"buoyantPimpleFoam", "foamRun -solver fluid"}},
      {"rhoSimpleFoam", {"rhoSimpleFoam", "foamRun -solver fluid"}},
      {"rhoPimpleFoam", {"rhoPimpleFoam", "foamRun -solver fluid"}},
      {"chtMultiRegionSimpleFoam", {"chtMultiRegionSimpleFoam", "foamMultiRun"}},
      {"chtMultiRegionFoam", {"chtMultiRegionFoam", "foamMultiRun"}},
      {"interFoam", {"interFoam", "foamRun -solver incompressibleVoF"}},
      {"potentialFoam", {"potentialFoam -writephi -initialiseUBCs", "potentialFoam -initialiseUBCs"}}};
  int tierOne = 0;
  for (const SolverDefinition &definition : registry.definitions()) {
    if (definition.tier != 1)
      continue;
    ++tierOne;
    ASSERT_TRUE(expected.contains(definition.id)) << definition.id.toStdString();
    const Command onEsi = esiAdapter->solverCommand(definition);
    // ESI's potentialFoam writes phi only when asked, Foundation's always
    EXPECT_EQ((QStringList{onEsi.program} + onEsi.arguments).join(' '), expected[definition.id].first);
    const Command onFoundation = foundationAdapter->solverCommand(definition);
    EXPECT_EQ((QStringList{onFoundation.program} + onFoundation.arguments).join(' '), expected[definition.id].second);
  }
  EXPECT_EQ(tierOne, expected.size());
}

TEST(SolverRegistryTest, BlueprintsAreSharedAndOverridden) {
  SolverRegistry registry;
  ASSERT_TRUE(registry.errors().isEmpty()) << registry.errors().join('\n').toStdString();
  // Four solvers share one blueprint; potentialFoam's override keeps only the flow
  EXPECT_EQ(registry.definition("simpleFoam")->blueprintRef, QStringLiteral("incompressibleSinglePhase"));
  EXPECT_EQ(registry.definition("simpleFoam")->modules(), (QStringList{"incompressibleFlow", "turbulence", "rheology"}));
  EXPECT_EQ(registry.definition("potentialFoam")->modules(), QStringList{"incompressibleFlow"});
  // multiphaseInterFoam takes any number of phases, and a fraction for each
  const Blueprint::CollectionSpec *phases = registry.definition("multiphaseInterFoam")->blueprint.collection("phases");
  ASSERT_NE(phases, nullptr);
  EXPECT_EQ(phases->max, Blueprint::kUnlimited);
  EXPECT_EQ(phases->fieldsFor, QStringLiteral("all"));
  EXPECT_EQ(registry.definition("interFoam")->blueprint.collection("phases")->max, 2);
  // A step named by id is the catalog's
  const Blueprint &cht = registry.definition("chtMultiRegionSimpleFoam")->blueprint;
  ASSERT_EQ(cht.steps.size(), 1);
  EXPECT_EQ(cht.steps.first().stage, QStringLiteral("regions"));
  EXPECT_EQ(cht.layout, QStringLiteral("multiRegion"));
}

TEST(SolverRegistryTest, SimpleFoamNeedsTheFieldsOfItsTurbulenceModel) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto solver = registry.createSolver("simpleFoam", *adapter);
  ASSERT_TRUE(solver);
  const auto fields = [&](const QString &model) { return solver->interpret(pitzDaily(model)).regions.first().fieldNames(); };
  EXPECT_EQ(fields("laminar"), (QStringList{"U", "p"}));
  EXPECT_EQ(fields("kEpsilon"), (QStringList{"U", "p", "k", "epsilon", "nut"}));
  EXPECT_EQ(fields("kOmegaSST"), (QStringList{"U", "p", "k", "omega", "nut"}));
  EXPECT_EQ(fields("SpalartAllmaras"), (QStringList{"U", "p", "nuTilda", "nut"}));
  const EffectiveCase effective = solver->interpret(pitzDaily("kEpsilon"));
  const EffectivePatch &wall = effective.regions.first().patches[2];
  EXPECT_TRUE(wall.bcs.value("nut").allowed.contains("nutkWallFunction"));
  EXPECT_TRUE(wall.bcs.value("U").allowed.contains("noSlip"));
}

TEST(SolverRegistryTest, VoFAndBuoyantSolversNeedTheFieldsOfTheirTables) {
  SolverRegistry registry;
  const auto adapter = esi();
  EXPECT_EQ(sorted(registry.createSolver("interFoam", *adapter)->interpret(damBreak()).regions.first().fieldNames()),
            sorted({"U", "p_rgh", "alpha.water"}));
  EXPECT_EQ(sorted(registry.createSolver("buoyantSimpleFoam", *adapter)->interpret(pitzDaily("kEpsilon")).regions.first().fieldNames()),
            sorted({"U", "p", "p_rgh", "T", "alphat", "k", "epsilon", "nut"}));
  CaseSetup solid;
  solid.tree.regions.first().type = QStringLiteral("solid");
  EXPECT_EQ(registry.createSolver("laplacianFoam", *adapter)->interpret(solid).regions.first().fieldNames(), QStringList{"T"});
}

TEST(SolverRegistryTest, SimpleFoamGeneratesPitzDailysFilesOnEsi) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto solver = registry.createSolver("simpleFoam", *adapter);
  DictBuilder builder;
  const QList<Issue> issues = solver->generate(solver->interpret(pitzDaily("kEpsilon")), builder);
  ASSERT_FALSE(hasErrors(issues));
  // As incompressible/simpleFoam/pitzDaily has them, less its streamlines
  EXPECT_EQ(builder.paths(), sorted({"0/U", "0/p", "0/k", "0/epsilon", "0/nut", "constant/transportProperties",
                                     "constant/turbulenceProperties", "system/controlDict", "system/fvSchemes",
                                     "system/fvSolution"}));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "application"), QStringLiteral("simpleFoam"));
  EXPECT_FALSE(node(builder, "system/controlDict", {})->contains("solver"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "startFrom"), QStringLiteral("latestTime"));
  // Each equation's residuals, kept for a continued run's plot; nut is not solved for
  EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "residuals"}, "type"), QStringLiteral("solverInfo"));
  EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "residuals"}, "libs"), QStringLiteral("(utilityFunctionObjects)"));
  EXPECT_FALSE(entry(builder, "system/controlDict", {"functions", "residuals"}, "fields").contains("nut"));
  EXPECT_EQ(entry(builder, "constant/transportProperties", {}, "transportModel"), QStringLiteral("Newtonian"));
  EXPECT_EQ(entry(builder, "constant/transportProperties", {}, "nu"), QStringLiteral("1e-05"));
  EXPECT_EQ(entry(builder, "constant/turbulenceProperties", {}, "simulationType"), QStringLiteral("RAS"));
  EXPECT_EQ(entry(builder, "constant/turbulenceProperties", {"RAS"}, "RASModel"), QStringLiteral("kEpsilon"));
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"ddtSchemes"}, "default"), QStringLiteral("steadyState"));
  // STORM's steady defaults, from a case that converges where pitzDaily's schemes did not
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "default"), QStringLiteral("bounded Gauss upwind"));
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,U)"), QStringLiteral("bounded Gauss upwind"));
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,epsilon)"), QStringLiteral("bounded Gauss upwind"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "consistent"), QStringLiteral("yes"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "nNonOrthogonalCorrectors"), QStringLiteral("1"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE", "residualControl"}, "p"), QStringLiteral("0.0001"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "p"}, "solver"), QStringLiteral("GAMG"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "p"}, "relTol"), QStringLiteral("0.01"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "p"}, "agglomerator"), QStringLiteral("faceAreaPair"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "U"}, "solver"), QStringLiteral("PBiCGStab"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "epsilon"}, "preconditioner"), QStringLiteral("DILU"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "fields"}, "p"), QStringLiteral("0.75"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "epsilon"), QStringLiteral("0.5"));
  EXPECT_EQ(node(builder, "system/fvSolution", {"solvers", "pcorr"}), nullptr);
  EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "U"), QStringLiteral("0.75"));
  EXPECT_FALSE(node(builder, "system/fvSolution", {"SIMPLE"})->contains("pRefCell"));
  EXPECT_EQ(entry(builder, "0/U", {"boundaryField", "inlet"}, "type"), QStringLiteral("fixedValue"));
  EXPECT_EQ(entry(builder, "0/U", {"boundaryField", "upperWall"}, "type"), QStringLiteral("noSlip"));
  EXPECT_EQ(entry(builder, "0/U", {"boundaryField", "frontAndBack"}, "type"), QStringLiteral("empty"));
  EXPECT_EQ(entry(builder, "0/p", {"boundaryField", "outlet"}, "type"), QStringLiteral("fixedValue"));
  EXPECT_EQ(entry(builder, "0/k", {"boundaryField", "lowerWall"}, "type"), QStringLiteral("kqRWallFunction"));
  EXPECT_EQ(entry(builder, "0/epsilon", {"boundaryField", "lowerWall"}, "type"), QStringLiteral("epsilonWallFunction"));
  EXPECT_EQ(entry(builder, "0/nut", {"boundaryField", "upperWall"}, "type"), QStringLiteral("nutkWallFunction"));
  EXPECT_EQ(entry(builder, "0/nut", {"boundaryField", "inlet"}, "type"), QStringLiteral("calculated"));
  EXPECT_EQ(builder.find("0/U")->foamClass, QStringLiteral("volVectorField"));
  EXPECT_EQ(entry(builder, "0/p", {}, "dimensions"), QStringLiteral("[0 2 -2 0 0 0 0]"));

  // And on disk, as OpenFOAM reads it
  QTemporaryDir dir;
  QString error;
  ASSERT_TRUE(writeDictionaries(dir.path(), builder, &error)) << error.toStdString();
  const QString controlDict = QString::fromUtf8(readFile(dir.filePath("system/controlDict")));
  EXPECT_TRUE(controlDict.contains("    class       dictionary;\n    location    \"system\";\n    object      controlDict;"));
  EXPECT_TRUE(controlDict.contains("\napplication     simpleFoam;\n"));
  const QString u = QString::fromUtf8(readFile(dir.filePath("0/U")));
  EXPECT_TRUE(u.contains("    class       volVectorField;"));
  EXPECT_TRUE(u.contains("boundaryField\n{\n    inlet\n    {\n        type            fixedValue;\n        value           uniform (10 0 0);\n    }"));
}

TEST(SolverRegistryTest, SimpleFoamGeneratesPitzDailySteadysFilesOnFoundation) {
  SolverRegistry registry;
  const auto adapter = foundation();
  const auto solver = registry.createSolver("simpleFoam", *adapter);
  DictBuilder builder;
  const EffectiveCase effective = solver->interpret(pitzDaily("kOmegaSST"));
  ASSERT_FALSE(hasErrors(solver->generate(effective, builder)));
  // As incompressibleFluid/pitzDailySteady has them, less its functions
  EXPECT_EQ(builder.paths(), sorted({"0/U", "0/p", "0/k", "0/omega", "0/nut", "constant/physicalProperties",
                                     "constant/momentumTransport", "system/controlDict", "system/fvSchemes",
                                     "system/fvSolution"}));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "application"), QStringLiteral("foamRun"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "solver"), QStringLiteral("incompressibleFluid"));
  EXPECT_EQ(entry(builder, "constant/physicalProperties", {}, "viscosityModel"), QStringLiteral("constant"));
  EXPECT_EQ(entry(builder, "constant/physicalProperties", {}, "nu"), QStringLiteral("1e-05"));
  EXPECT_EQ(entry(builder, "constant/momentumTransport", {"RAS"}, "model"), QStringLiteral("kOmegaSST"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "pcorr"}, "solver"), QStringLiteral("GAMG"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "consistent"), QStringLiteral("yes"));
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"wallDist"}, "method"), QStringLiteral("meshWave"));
  EXPECT_EQ(entry(builder, "0/omega", {"boundaryField", "upperWall"}, "type"), QStringLiteral("omegaWallFunction"));
  // etc/caseDicts/functions/numerical/residuals.cfg
  EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "residuals"}, "type"), QStringLiteral("residuals"));
  EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "residuals"}, "libs"), QStringLiteral("(\"libutilityFunctionObjects.so\")"));
  EXPECT_EQ(solver->runSteps(effective).last(), (Command{"foamRun", {"-solver", "incompressibleFluid"}, {}, false}));
}

TEST(SolverRegistryTest, TransientAndParallelCasesGetTheirBlocksAndSteps) {
  SolverRegistry registry;
  const auto adapter = esi();
  CaseSetup setup = pitzDaily("kEpsilon");
  setup.values.set("case/run/processors", 4);
  setup.values.set("case/run/initializeFlow", true);
  const auto pimple = registry.createSolver("pimpleFoam", *adapter);
  const EffectiveCase effective = pimple->interpret(setup);
  DictBuilder builder;
  ASSERT_FALSE(hasErrors(pimple->generate(effective, builder)));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"PIMPLE"}, "nOuterCorrectors"), QStringLiteral("1"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "pFinal"}, "relTol"), QStringLiteral("0"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "epsilonFinal"}, "solver"), QStringLiteral("PBiCGStab"));
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "default"), QStringLiteral("none"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "adjustTimeStep"), QStringLiteral("yes"));
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,U)"), QStringLiteral("Gauss linearUpwind grad(U)"));
  EXPECT_EQ(entry(builder, "system/decomposeParDict", {}, "numberOfSubdomains"), QStringLiteral("4"));
  QList<Command> pimpleSteps = pimple->runSteps(effective);
  pimpleSteps.removeIf([](const Command &command) { return command.program == QLatin1String("foamDictionary"); });
  // potentialFoam rewrites U and p, so 0 is copied from 0.orig first
  EXPECT_EQ(pimpleSteps, (QList<Command>{{"restore0Dir", {}, {}, false},
                                                         {"potentialFoam", {"-writephi", "-initialiseUBCs"}, {}, false},
                                                         {"decomposePar", {"-force"}, {}, false},
                                                         {"pimpleFoam", {"-parallel"}, {}, true},
                                                         {"reconstructPar", {}, {}, false}}));
  // ESI's pisoFoam reads PISO, with its pressure correctors only (pisoFoam/RAS/cavity);
  // Foundation runs it as PIMPLE
  const auto piso = registry.createSolver("pisoFoam", *adapter);
  DictBuilder pisoFiles;
  ASSERT_FALSE(hasErrors(piso->generate(piso->interpret(pitzDaily("kEpsilon")), pisoFiles)));
  EXPECT_EQ(entry(pisoFiles, "system/fvSolution", {"PISO"}, "nCorrectors"), QStringLiteral("2"));
  EXPECT_FALSE(node(pisoFiles, "system/fvSolution", {"PISO"})->contains("nOuterCorrectors"));
  EXPECT_EQ(entry(pisoFiles, "constant/turbulenceProperties", {"RAS"}, "RASModel"), QStringLiteral("kEpsilon"));
  const auto foundationAdapter = foundation();
  const auto foundationPiso = registry.createSolver("pisoFoam", *foundationAdapter);
  DictBuilder foundationFiles;
  ASSERT_FALSE(hasErrors(foundationPiso->generate(foundationPiso->interpret(pitzDaily("kEpsilon")), foundationFiles)));
  EXPECT_NE(node(foundationFiles, "system/fvSolution", {"PIMPLE"}), nullptr);
}

TEST(SolverRegistryTest, UnfinishedPhysicsWritesNothing) {
  SolverRegistry registry;
  const auto adapter = esi();
  // Compressible flow without gravity: its thermophysics is written for buoyant solvers only
  for (const QString &id : {QStringLiteral("rhoSimpleFoam"), QStringLiteral("rhoPimpleFoam"), QStringLiteral("rhoCentralFoam")}) {
    CaseSetup setup = pitzDaily("kEpsilon");
    setup.values.set("regions/fluid/material", "Air");
    const auto solver = registry.createSolver(id, *adapter);
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(solver->interpret(setup), builder);
    EXPECT_TRUE(hasErrors(issues)) << id.toStdString();
    EXPECT_TRUE(std::any_of(issues.cbegin(), issues.cend(),
                            [](const Issue &issue) { return issue.message.startsWith("not implemented yet: "); }))
        << id.toStdString();
    EXPECT_TRUE(builder.isEmpty()) << id.toStdString();
  }
}

TEST(SolverRegistryTest, SettingsTheSolverCannotTakeAreDormantNotErrors) {
  SolverRegistry registry;
  const auto adapter = esi();
  // simpleFoam has no LES, and icoFoam no turbulence module: each uses what it has
  const auto simple = registry.createSolver("simpleFoam", *adapter);
  const EffectiveCase les = simple->interpret(pitzDaily("Smagorinsky"));
  EXPECT_FALSE(hasErrors(simple->validate(les)));
  EXPECT_EQ(les.regions.first().option("turbulence", "model").toString(), QStringLiteral("kOmegaSST"));
  EXPECT_FALSE(les.applies("regions/fluid/modules/turbulence/model"));
  const auto ico = registry.createSolver("icoFoam", *adapter);
  const EffectiveCase laminar = ico->interpret(pitzDaily("kEpsilon"));
  EXPECT_FALSE(hasErrors(ico->validate(laminar)));
  EXPECT_FALSE(laminar.regions.first().hasModule("turbulence"));
  EXPECT_FALSE(laminar.applies("regions/fluid/modules/turbulence/model"));
  EXPECT_FALSE(laminar.regions.first().hasField("k"));
  // A closed box needs a pressure reference
  CaseSetup closed = pitzDaily("laminar");
  setRole(closed, "fluid", "outlet", "wall");
  DictBuilder builder;
  const EffectiveCase effective = simple->interpret(closed);
  ASSERT_FALSE(hasErrors(simple->generate(effective, builder)));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "pRefCell"), QStringLiteral("0"));
  EXPECT_TRUE(std::any_of(effective.issues.cbegin(), effective.issues.cend(),
                          [](const Issue &issue) { return issue.message.contains("pRefCell"); }));
}

namespace {

// Generates simpleFoam on pitzDaily's mesh and runs it a few iterations with this
// installation, whose tutorial supplies the blockMeshDict
void runPitzDaily(const QString &bashrc, FoamEnvironment::Variant variant, const QString &tutorial,
                  const QString &turbulence) {
  FoamEnvironment environment(bashrc);
  ASSERT_TRUE(environment.found()) << environment.error().toStdString();
  ASSERT_EQ(environment.variant(), variant);
  const auto adapter = IForkAdapter::create(variant, environment.version());
  SolverRegistry registry;
  const auto solver = registry.createSolver("simpleFoam", *adapter);

  QTemporaryDir dir;
  CaseSetup setup = pitzDaily(turbulence);
  setup.values.set("case/time/endTime", 5);
  setup.values.set("case/time/writeInterval", 5);
  const EffectiveCase effective = solver->interpret(setup);
  DictBuilder builder;
  ASSERT_FALSE(hasErrors(solver->generate(effective, builder)));
  QString error;
  ASSERT_TRUE(writeDictionaries(dir.path(), builder, &error)) << error.toStdString();
  const QString blockMeshDict = QDir(environment.root()).filePath("tutorials/" + tutorial + "/system/blockMeshDict");
  ASSERT_TRUE(QFile::copy(blockMeshDict, dir.filePath("system/blockMeshDict"))) << blockMeshDict.toStdString();

  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  QList<Command> steps = {{"blockMesh", {}, {}, false}};
  steps += solver->runSteps(effective);
  for (const Command &step : steps) {
    // STORM's own step: 0 from 0.orig, where setFields or potentialFoam rewrites it
    if (step.restoresInitialFields()) {
      ASSERT_TRUE(restoreInitialFields(dir.path(), &error)) << error.toStdString();
      continue;
    }
    ASSERT_TRUE(runner.run(step.program, step.arguments, dir.path()));
    ASSERT_TRUE(pumpUntil([&] { return !runner.isRunning(); }, 120000));
    ASSERT_EQ(runner.state(), FoamJobRunner::State::Completed)
        << step.program.toStdString() << ": " << readFile(runner.logFilePath()).right(2000).toStdString();
  }
  EXPECT_TRUE(QFile::exists(dir.filePath("5/U")));
  // The residuals function object wrote each step's, by component as the log has them
  const ResidualHistory::Series residuals = ResidualHistory::read(dir.path());
  EXPECT_EQ(residuals.points.value("p").size(), 5) << residuals.order.join(' ').toStdString();
  EXPECT_EQ(residuals.points.value("Ux").size(), 5);
  EXPECT_EQ(residuals.points.value(turbulence == "kEpsilon" ? "epsilon" : "omega").size(), 5);
}

} // namespace

// Set STORM_TEST_BASHRC to an installed ESI OpenFOAM's etc/bashrc to run this
TEST(SolverRegistryInstallTest, SimpleFoamRunsOnTheGeneratedEsiCase) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runPitzDaily(bashrc, FoamEnvironment::Variant::Esi, "incompressible/simpleFoam/pitzDaily", "kEpsilon");
  runPitzDaily(bashrc, FoamEnvironment::Variant::Esi, "incompressible/simpleFoam/pitzDaily", "kOmegaSST");
}

// Set STORM_TEST_FOUNDATION_BASHRC to an installed Foundation OpenFOAM (11 or later)'s
// etc/bashrc to run this
TEST(SolverRegistryInstallTest, SimpleFoamRunsOnTheGeneratedFoundationCase) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runPitzDaily(bashrc, FoamEnvironment::Variant::Foundation, "incompressibleFluid/pitzDailySteady", "kEpsilon");
  runPitzDaily(bashrc, FoamEnvironment::Variant::Foundation, "incompressibleFluid/pitzDailySteady", "kOmegaSST");
}
