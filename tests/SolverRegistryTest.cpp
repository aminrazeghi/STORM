#include "FakeFoamInstall.h"
#include "JsonSchemaCheck.h"

#include "cfdengine/CaseWriter.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/solvers/ForkAdapter.h"
#include "cfdengine/solvers/IPhysicsModule.h"
#include "cfdengine/solvers/SolverRegistry.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace {

QByteArray readFile(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

std::unique_ptr<IForkAdapter> esi() { return IForkAdapter::create(FoamEnvironment::Variant::Esi, QVersionNumber(2606)); }
std::unique_ptr<IForkAdapter> foundation() {
  return IForkAdapter::create(FoamEnvironment::Variant::Foundation, QVersionNumber(12));
}

// pitzDaily's patches
Region pitzDailyRegion(const QString &turbulence) {
  Region region;
  region.values[QStringLiteral("turbulence.model")] = turbulence;
  region.patches = {{QStringLiteral("inlet"), QStringLiteral("inlet")},
                    {QStringLiteral("outlet"), QStringLiteral("outlet")},
                    {QStringLiteral("upperWall"), QStringLiteral("wall")},
                    {QStringLiteral("lowerWall"), QStringLiteral("wall")},
                    {QStringLiteral("frontAndBack"), QStringLiteral("empty")}};
  return region;
}

CaseModel pitzDailyCase(const QString &turbulence) {
  CaseModel model;
  model.solver = QStringLiteral("simpleFoam");
  model.regions = {pitzDailyRegion(turbulence)};
  return model;
}

const DictNode *node(const DictBuilder &builder, const QString &file, const QStringList &keys) {
  const DictFile *found = builder.find(file);
  const DictNode *current = found ? &found->root : nullptr;
  for (const QString &key : keys)
    current = current ? current->child(key) : nullptr;
  return current;
}

QString entry(const DictBuilder &builder, const QString &file, const QStringList &keys, const QString &key) {
  const DictNode *found = node(builder, file, keys);
  return found ? found->value(key) : QString();
}

QStringList sorted(QStringList list) {
  list.sort();
  return list;
}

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
    {"interFoam", {"fluid", "incompressible", "", "transient", "vof", "isothermal", "buoyant", "laminar,rans,les", "newtonian,non-newtonian", "single-region"}},
    {"multiphaseInterFoam", {"fluid", "incompressible", "", "transient", "vof-multi", "isothermal", "buoyant", "laminar,rans,les", "newtonian", "single-region"}},
    {"compressibleInterFoam", {"fluid", "compressible", "low-mach", "transient", "vof", "heat-transfer", "buoyant", "laminar,rans,les", "newtonian", "single-region"}},
    {"driftFluxFoam", {"fluid", "incompressible", "", "transient", "drift-flux", "isothermal", "buoyant", "laminar,rans", "non-newtonian", "single-region"}},
    {"multiphaseEulerFoam", {"fluid", "compressible", "low-mach", "transient", "euler-euler", "heat-transfer", "buoyant", "laminar,rans,les", "newtonian", "single-region"}},
    {"potentialFoam", {"fluid", "incompressible", "", "", "single-phase", "isothermal", "no-gravity", "", "", "single-region"}},
};
const char *const kFacetOrder[10] = {"domain", "compressibility", "speed", "time", "phases",
                                     "energy", "gravity", "turbulence", "rheology", "regions"};

} // namespace

TEST(SolverRegistryTest, SolversJsonMatchesItsSchemaAndLoadsWithoutErrors) {
  const QString directory = QStringLiteral(RYUJIN_SOLVERS_DIR);
  const QJsonDocument schema = QJsonDocument::fromJson(readFile(directory + QStringLiteral("/solvers.schema.json")));
  const QJsonDocument solvers = QJsonDocument::fromJson(readFile(directory + QStringLiteral("/solvers.json")));
  ASSERT_TRUE(schema.isObject());
  ASSERT_TRUE(solvers.isObject());
  const QStringList schemaErrors = JsonSchemaCheck(schema.object()).errors(solvers.object());
  EXPECT_TRUE(schemaErrors.isEmpty()) << schemaErrors.join('\n').toStdString();

  // The one bundled as a resource
  SolverRegistry registry;
  EXPECT_TRUE(registry.errors().isEmpty()) << registry.errors().join('\n').toStdString();
  EXPECT_EQ(registry.definitions().size(), 18);
}

TEST(SolverRegistryTest, SchemaCheckCatchesWhatIsWrong) {
  const QJsonDocument schema = QJsonDocument::fromJson(readFile(QStringLiteral(RYUJIN_SOLVERS_DIR "/solvers.schema.json")));
  QJsonObject broken = QJsonDocument::fromJson(readFile(QStringLiteral(RYUJIN_SOLVERS_DIR "/solvers.json"))).object();
  QJsonArray solvers = broken[QStringLiteral("solvers")].toArray();
  QJsonObject first = solvers[0].toObject();
  first[QStringLiteral("family")] = QStringLiteral("magic");
  first.remove(QStringLiteral("tier"));
  solvers[0] = first;
  broken[QStringLiteral("solvers")] = solvers;
  EXPECT_EQ(JsonSchemaCheck(schema.object()).errors(broken).size(), 2);
}

TEST(SolverRegistryTest, LoadingReportsEveryError) {
  SolverRegistry registry;
  const bool loaded = registry.load(R"({
    "version": "1",
    "facets": [ { "id": "time", "label": "Time", "type": "single", "values": ["steady", "transient"] },
                { "id": "role", "label": "Role", "type": "single", "values": ["main", "init"] },
                { "id": "tier", "label": "Tier", "type": "single", "values": ["tier-1", "tier-2"] } ],
    "solvers": [
      { "id": "a", "displayName": "A", "family": "segregated", "modules": ["incompressibleFlow", "warpDrive"],
        "tags": { "time": ["sometimes"] }, "executable": { "esi": { "cmd": "a" } }, "role": "main", "tier": 1, "hidden": false },
      { "id": "b", "displayName": "B", "family": "segregated", "modules": ["turbulence"],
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
  // ◐ and the roles, tiers, and hidden mappings of §2.2 and note 1
  EXPECT_EQ(registry.definition("rhoSimpleFoam")->limited.value("rheology"), QStringList{"non-newtonian"});
  EXPECT_EQ(registry.definition("multiphaseInterFoam")->limited.value("rheology"), QStringList{"non-newtonian"});
  EXPECT_EQ(registry.definition("potentialFoam")->role, QStringLiteral("init"));
  EXPECT_TRUE(registry.definition("pisoFoam")->hidden);
  EXPECT_TRUE(registry.definition("icoFoam")->hidden);
  EXPECT_FALSE(registry.definition("pimpleFoam")->hidden);
  EXPECT_EQ(registry.definition("laplacianFoam")->tier, 2);
  EXPECT_EQ(registry.definition("interFoam")->tier, 1);
}

TEST(SolverRegistryTest, FacetQueriesNarrowTheSolvers) {
  SolverRegistry registry;
  EXPECT_TRUE(registry.matchingSolvers({{"time", "steady"}, {"phases", "vof"}}).isEmpty());
  EXPECT_EQ(registry.availableTagValues("time", {{"phases", "vof"}}), QStringList{"transient"});
  EXPECT_EQ(registry.resolveSolver({{"compressibility", "incompressible"}, {"time", "steady"}, {"phases", "single-phase"}}),
            (QVariantMap{{"solver", "simpleFoam"}}));
  // Turbulence does not pick a solver
  EXPECT_EQ(registry.resolveSolver({{"compressibility", "incompressible"}, {"time", "transient"},
                                    {"phases", "single-phase"}, {"turbulence", "les"}}),
            (QVariantMap{{"solver", "pimpleFoam"}}));
  EXPECT_EQ(registry.resolveSolver({{"compressibility", "compressible"}, {"time", "steady"}})
                .value("candidates").toStringList(),
            (QStringList{"buoyantSimpleFoam", "rhoSimpleFoam", "chtMultiRegionSimpleFoam"}));
}

TEST(SolverRegistryTest, HiddenAndInitSolversAreLeftOutUnlessAskedFor) {
  SolverRegistry registry;
  const QVariantMap incompressible{{"compressibility", "incompressible"}, {"phases", "single-phase"}};
  EXPECT_EQ(registry.matchingSolvers(incompressible), (QStringList{"simpleFoam", "pimpleFoam"}));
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
      {"potentialFoam", {"potentialFoam", "potentialFoam"}}};
  int tierOne = 0;
  for (const SolverDefinition &definition : registry.definitions()) {
    if (definition.tier != 1)
      continue;
    ++tierOne;
    ASSERT_TRUE(expected.contains(definition.id)) << definition.id.toStdString();
    const Command onEsi = esiAdapter->solverCommand(definition);
    EXPECT_EQ(onEsi.program, expected[definition.id].first);
    EXPECT_TRUE(onEsi.arguments.isEmpty());
    const Command onFoundation = foundationAdapter->solverCommand(definition);
    EXPECT_EQ((QStringList{onFoundation.program} + onFoundation.arguments).join(' '), expected[definition.id].second);
  }
  EXPECT_EQ(tierOne, expected.size());
}

TEST(SolverRegistryTest, SimpleFoamNeedsTheFieldsOfItsTurbulenceModel) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto solver = registry.createSolver("simpleFoam", *adapter);
  ASSERT_TRUE(solver);
  EXPECT_EQ(solver->requiredFields(pitzDailyRegion("laminar")), (QStringList{"U", "p"}));
  EXPECT_EQ(solver->requiredFields(pitzDailyRegion("kEpsilon")), (QStringList{"U", "p", "k", "epsilon", "nut"}));
  EXPECT_EQ(solver->requiredFields(pitzDailyRegion("kOmegaSST")), (QStringList{"U", "p", "k", "omega", "nut"}));
  EXPECT_EQ(solver->requiredFields(pitzDailyRegion("SpalartAllmaras")), (QStringList{"U", "p", "nuTilda", "nut"}));
  EXPECT_TRUE(solver->validBcTypes("nut").contains("nutkWallFunction"));
  EXPECT_TRUE(solver->validBcTypes("U").contains("noSlip"));
}

TEST(SolverRegistryTest, VoFAndBuoyantSolversNeedTheFieldsOfTheirTables) {
  SolverRegistry registry;
  const auto adapter = esi();
  Region laminar = pitzDailyRegion("laminar");
  EXPECT_EQ(sorted(registry.createSolver("interFoam", *adapter)->requiredFields(laminar)),
            sorted({"U", "p_rgh", "alpha.water"}));
  EXPECT_EQ(sorted(registry.createSolver("buoyantSimpleFoam", *adapter)->requiredFields(pitzDailyRegion("kEpsilon"))),
            sorted({"U", "p", "p_rgh", "T", "alphat", "k", "epsilon", "nut"}));
  EXPECT_EQ(registry.createSolver("laplacianFoam", *adapter)->requiredFields(Region{QStringLiteral("region0"), QStringLiteral("solid"), {}, {}}),
            QStringList{"T"});
}

TEST(SolverRegistryTest, SimpleFoamGeneratesPitzDailysFilesOnEsi) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto solver = registry.createSolver("simpleFoam", *adapter);
  DictBuilder builder;
  const QList<Issue> issues = solver->generate(pitzDailyCase("kEpsilon"), builder);
  ASSERT_FALSE(hasErrors(issues));
  // As incompressible/simpleFoam/pitzDaily has them, less its streamlines
  EXPECT_EQ(builder.paths(), sorted({"0/U", "0/p", "0/k", "0/epsilon", "0/nut", "constant/transportProperties",
                                     "constant/turbulenceProperties", "system/controlDict", "system/fvSchemes",
                                     "system/fvSolution"}));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "application"), QStringLiteral("simpleFoam"));
  EXPECT_FALSE(node(builder, "system/controlDict", {})->contains("solver"));
  EXPECT_EQ(entry(builder, "constant/transportProperties", {}, "transportModel"), QStringLiteral("Newtonian"));
  EXPECT_EQ(entry(builder, "constant/transportProperties", {}, "nu"), QStringLiteral("1e-05"));
  EXPECT_EQ(entry(builder, "constant/turbulenceProperties", {}, "simulationType"), QStringLiteral("RAS"));
  EXPECT_EQ(entry(builder, "constant/turbulenceProperties", {"RAS"}, "RASModel"), QStringLiteral("kEpsilon"));
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"ddtSchemes"}, "default"), QStringLiteral("steadyState"));
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,U)"), QStringLiteral("bounded Gauss linearUpwind grad(U)"));
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,epsilon)"), QStringLiteral("bounded Gauss limitedLinear 1"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "consistent"), QStringLiteral("yes"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE", "residualControl"}, "p"), QStringLiteral("0.01"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "p"}, "solver"), QStringLiteral("GAMG"));
  EXPECT_EQ(node(builder, "system/fvSolution", {"solvers", "pcorr"}), nullptr);
  EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "U"), QStringLiteral("0.9"));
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
  ASSERT_FALSE(hasErrors(solver->generate(pitzDailyCase("kOmegaSST"), builder)));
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
  EXPECT_EQ(solver->runSteps(pitzDailyCase("kOmegaSST")),
            (QList<Command>{{"foamRun", {"-solver", "incompressibleFluid"}, {}, false}}));
}

TEST(SolverRegistryTest, TransientAndParallelCasesGetTheirBlocksAndSteps) {
  SolverRegistry registry;
  const auto adapter = esi();
  CaseModel model = pitzDailyCase("kEpsilon");
  model.runControls = {{"processors", 4}, {"initializeFlow", true}};
  const auto pimple = registry.createSolver("pimpleFoam", *adapter);
  DictBuilder builder;
  ASSERT_FALSE(hasErrors(pimple->generate(model, builder)));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"PIMPLE"}, "nOuterCorrectors"), QStringLiteral("1"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "pFinal"}, "relTol"), QStringLiteral("0"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "\"(k|epsilon)Final\""}, "solver"), QStringLiteral("smoothSolver"));
  EXPECT_EQ(entry(builder, "system/controlDict", {}, "adjustTimeStep"), QStringLiteral("yes"));
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,U)"), QStringLiteral("Gauss linearUpwind grad(U)"));
  EXPECT_EQ(entry(builder, "system/decomposeParDict", {}, "numberOfSubdomains"), QStringLiteral("4"));
  EXPECT_EQ(pimple->runSteps(model), (QList<Command>{{"potentialFoam", {}, {}, false},
                                                     {"decomposePar", {"-force"}, {}, false},
                                                     {"pimpleFoam", {"-parallel"}, {}, true},
                                                     {"reconstructPar", {}, {}, false}}));
  // ESI's pisoFoam reads PISO; Foundation runs it as PIMPLE
  DictBuilder piso;
  ASSERT_FALSE(hasErrors(registry.createSolver("pisoFoam", *adapter)->generate(pitzDailyCase("kEpsilon"), piso)));
  EXPECT_EQ(entry(piso, "system/fvSolution", {"PISO"}, "nOuterCorrectors"), QStringLiteral("1"));
  const auto foundationAdapter = foundation();
  DictBuilder foundationPiso;
  ASSERT_FALSE(hasErrors(registry.createSolver("pisoFoam", *foundationAdapter)->generate(pitzDailyCase("kEpsilon"), foundationPiso)));
  EXPECT_NE(node(foundationPiso, "system/fvSolution", {"PIMPLE"}), nullptr);
}

TEST(SolverRegistryTest, UnfinishedPhysicsWritesNothing) {
  SolverRegistry registry;
  const auto adapter = esi();
  for (const QString &id : {QStringLiteral("buoyantSimpleFoam"), QStringLiteral("interFoam"), QStringLiteral("rhoCentralFoam")}) {
    DictBuilder builder;
    const QList<Issue> issues = registry.createSolver(id, *adapter)->generate(pitzDailyCase("kEpsilon"), builder);
    EXPECT_TRUE(hasErrors(issues)) << id.toStdString();
    EXPECT_TRUE(std::any_of(issues.cbegin(), issues.cend(),
                            [](const Issue &issue) { return issue.message.startsWith("not implemented yet: "); }));
    EXPECT_TRUE(builder.isEmpty()) << id.toStdString();
  }
  // A multi-region solver still knows how its case is run
  CaseModel cht = pitzDailyCase("kEpsilon");
  cht.regions.append(Region{QStringLiteral("heater"), QStringLiteral("solid"), {}, {}});
  const auto multiRegion = registry.createSolver("chtMultiRegionSimpleFoam", *adapter);
  EXPECT_EQ(multiRegion->runSteps(cht).first().program, QStringLiteral("splitMeshRegions"));
  EXPECT_EQ(multiRegion->requiredFields(cht.regions[1]), QStringList{"T"});
}

TEST(SolverRegistryTest, SettingsTheSolverDoesNotSupportAreErrors) {
  SolverRegistry registry;
  const auto adapter = esi();
  DictBuilder builder;
  // simpleFoam has no LES, and icoFoam no turbulence at all
  QList<Issue> issues = registry.createSolver("simpleFoam", *adapter)->validate(pitzDailyCase("Smagorinsky"));
  EXPECT_TRUE(hasErrors(issues));
  issues = registry.createSolver("icoFoam", *adapter)->validate(pitzDailyCase("kEpsilon"));
  EXPECT_TRUE(hasErrors(issues));
  EXPECT_FALSE(hasErrors(registry.createSolver("icoFoam", *adapter)->validate(pitzDailyCase("laminar"))));
  // A closed box needs a pressure reference
  CaseModel closed = pitzDailyCase("laminar");
  closed.regions[0].patches[1].type = QStringLiteral("wall");
  ASSERT_FALSE(hasErrors(registry.createSolver("simpleFoam", *adapter)->generate(closed, builder)));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "pRefCell"), QStringLiteral("0"));
}

TEST(SolverRegistryTest, RegionsAreSavedWithTheProject) {
  CaseModel model = pitzDailyCase("kOmegaSST");
  model.runControls = {{"endTime", 500}};
  QJsonObject obj;
  model.writeTo(obj);
  const CaseModel loaded = CaseModel::fromJson(obj);
  EXPECT_EQ(loaded.regions, model.regions);
  EXPECT_EQ(loaded.runControls.value("endTime").toInt(), 500);
  // A project from before has the one fluid region
  const CaseModel old = CaseModel::fromJson(QJsonObject{{"solver", "simpleFoam"}});
  ASSERT_EQ(old.regions.size(), 1);
  EXPECT_EQ(old.regions[0].type, QStringLiteral("fluid"));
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
  CaseModel model = pitzDailyCase(turbulence);
  model.runControls = {{"endTime", 5}, {"writeInterval", 5}};
  DictBuilder builder;
  const QList<Issue> issues = solver->generate(model, builder);
  ASSERT_FALSE(hasErrors(issues));
  QString error;
  ASSERT_TRUE(writeDictionaries(dir.path(), builder, &error)) << error.toStdString();
  const QString blockMeshDict = QDir(environment.root()).filePath("tutorials/" + tutorial + "/system/blockMeshDict");
  ASSERT_TRUE(QFile::copy(blockMeshDict, dir.filePath("system/blockMeshDict"))) << blockMeshDict.toStdString();

  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  QList<Command> steps = {{"blockMesh", {}, {}, false}};
  steps += solver->runSteps(model);
  for (const Command &step : steps) {
    ASSERT_TRUE(runner.run(step.program, step.arguments, dir.path()));
    ASSERT_TRUE(pumpUntil([&] { return !runner.isRunning(); }, 120000));
    ASSERT_EQ(runner.state(), FoamJobRunner::State::Completed)
        << step.program.toStdString() << ": " << readFile(runner.logFilePath()).right(2000).toStdString();
  }
  EXPECT_TRUE(QFile::exists(dir.filePath("5/U")));
}

} // namespace

// Set RYUJIN_TEST_BASHRC to an installed ESI OpenFOAM's etc/bashrc to run this
TEST(SolverRegistryInstallTest, SimpleFoamRunsOnTheGeneratedEsiCase) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_BASHRC is not set";
  runPitzDaily(bashrc, FoamEnvironment::Variant::Esi, "incompressible/simpleFoam/pitzDaily", "kEpsilon");
  runPitzDaily(bashrc, FoamEnvironment::Variant::Esi, "incompressible/simpleFoam/pitzDaily", "kOmegaSST");
}

// Set RYUJIN_TEST_FOUNDATION_BASHRC to an installed Foundation OpenFOAM (11 or later)'s
// etc/bashrc to run this
TEST(SolverRegistryInstallTest, SimpleFoamRunsOnTheGeneratedFoundationCase) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_FOUNDATION_BASHRC is not set";
  runPitzDaily(bashrc, FoamEnvironment::Variant::Foundation, "incompressibleFluid/pitzDailySteady", "kEpsilon");
  runPitzDaily(bashrc, FoamEnvironment::Variant::Foundation, "incompressibleFluid/pitzDailySteady", "kOmegaSST");
}
