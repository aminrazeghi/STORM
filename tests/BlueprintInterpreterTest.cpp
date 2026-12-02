#include "SolverCases.h"

#include "cfdengine/solvers/BlueprintInterpreter.h"
#include "cfdengine/solvers/SolverRegistry.h"

#include <QJsonDocument>

#include <gtest/gtest.h>

using namespace cases;

namespace {

bool hasIssue(const QList<Issue> &issues, Issue::Severity severity, const QString &text) {
  return std::any_of(issues.cbegin(), issues.cend(),
                     [&](const Issue &issue) { return issue.severity == severity && issue.message.contains(text); });
}

class BlueprintInterpreterTest : public ::testing::Test {
protected:
  EffectiveCase interpret(const QString &solver, const CaseSetup &setup) {
    return m_registry.createSolver(solver, *m_adapter)->interpret(setup);
  }

  SolverRegistry m_registry;
  std::unique_ptr<IForkAdapter> m_adapter = esi();
};

} // namespace

TEST_F(BlueprintInterpreterTest, ASingleRegionCaseIsOneFluidRegion) {
  const EffectiveCase effective = interpret("simpleFoam", pitzDaily("kOmegaSST"));
  ASSERT_EQ(effective.regions.size(), 1);
  EXPECT_EQ(effective.layout, QStringLiteral("singleRegion"));
  EXPECT_EQ(effective.regions.first().fieldNames(), (QStringList{"U", "p", "k", "omega", "nut"}));
  EXPECT_EQ(interpret("simpleFoam", pitzDaily("laminar")).regions.first().fieldNames(), (QStringList{"U", "p"}));
  EXPECT_EQ(effective.regions.first().facets.value("turbulence"), QStringLiteral("rans"));
  EXPECT_FALSE(hasErrors(effective.issues));
}

TEST_F(BlueprintInterpreterTest, TwoPhasesGiveOneFractionAndOtherCountsAreErrors) {
  const EffectiveCase effective = interpret("interFoam", damBreak());
  EXPECT_FALSE(hasErrors(effective.issues)) << effective.issues.first().message.toStdString();
  const EffectiveRegion &region = effective.regions.first();
  EXPECT_TRUE(region.hasField("alpha.water"));
  EXPECT_FALSE(region.hasField("alpha.air"));
  // p_rgh in place of p
  EXPECT_FALSE(region.hasField("p"));
  EXPECT_EQ(region.collection("phases")->pairs.value("air+water").value("sigma").toDouble(), 0.07);
  EXPECT_EQ(region.collection("phases")->items.first().material.value("rho").toDouble(), 1000);

  CaseSetup one = damBreak();
  one.tree.regions.first().collections["phases"] = {"water"};
  EXPECT_TRUE(hasIssue(interpret("interFoam", one).issues, Issue::Severity::Error, "needs 2 to 2 phases"));
  CaseSetup three = damBreak();
  three.tree.regions.first().collections["phases"] = {"water", "air", "oil"};
  three.values.set("regions/fluid/phases/oil/material", "Water");
  EXPECT_TRUE(hasIssue(interpret("interFoam", three).issues, Issue::Severity::Error, "needs 2 to 2 phases"));
  // multiphaseInterFoam takes three, each with its own fraction
  const EffectiveCase multiphase = interpret("multiphaseInterFoam", three);
  EXPECT_FALSE(hasIssue(multiphase.issues, Issue::Severity::Error, "phases"));
  EXPECT_TRUE(multiphase.regions.first().hasField("alpha.oil"));
  EXPECT_TRUE(multiphase.regions.first().hasField("alpha.air"));
}

TEST_F(BlueprintInterpreterTest, RegionsCoupleAtTheirInterface) {
  const EffectiveCase effective = interpret("chtMultiRegionSimpleFoam", heatedPipe());
  EXPECT_TRUE(effective.multiRegion());
  ASSERT_EQ(effective.regions.size(), 2);
  ASSERT_EQ(effective.interfaces.size(), 1);
  EXPECT_EQ(effective.interfaces.first().name, QStringLiteral("fluid_to_solid"));
  const auto patchOf = [&](const QString &region, const QString &name) {
    for (const EffectivePatch &patch : effective.region(region)->patches) {
      if (patch.name == name)
        return patch;
    }
    return EffectivePatch();
  };
  const EffectivePatch fluidSide = patchOf("fluid", "fluid_to_solid");
  const EffectivePatch solidSide = patchOf("solid", "solid_to_fluid");
  EXPECT_EQ(fluidSide.role, QStringLiteral("interface"));
  EXPECT_EQ(fluidSide.neighbour, QStringLiteral("solid"));
  EXPECT_EQ(fluidSide.bcs.value("T").type, QStringLiteral("compressible::turbulentTemperatureCoupledBaffleMixed"));
  EXPECT_EQ(solidSide.bcs.value("T").type, QStringLiteral("compressible::turbulentTemperatureCoupledBaffleMixed"));
  EXPECT_EQ(fluidSide.bcs.value("T").params.value("kappaMethod").toString(), QStringLiteral("fluidThermo"));
  EXPECT_EQ(solidSide.bcs.value("T").params.value("kappaMethod").toString(), QStringLiteral("solidThermo"));
  // To the fields that do not couple, an interface is a wall
  EXPECT_EQ(fluidSide.bcs.value("U").type, QStringLiteral("noSlip"));
  // T, and the p a conjugate heat transfer solid's thermophysical model reads
  EXPECT_EQ(effective.region("solid")->fieldNames(), (QStringList{"T", "p"}));
  EXPECT_EQ(effective.region("solid")->material.value("kappa").toDouble(), 80);
  // Its settings are the interface's, on both sides
  EXPECT_TRUE(effective.applies("interfaces/fluid_to_solid/T/value"));

  // Before the mesh is split, every pair of regions that can couple is taken to
  CaseSetup unsplit = heatedPipe();
  unsplit.tree.regions[0].patches = {"inlet", "outlet"};
  unsplit.tree.regions[1].patches = {"outerWall"};
  EXPECT_EQ(interpret("chtMultiRegionSimpleFoam", unsplit).interfaces.size(), 1);
  // A single-region solver has no place for a second region
  EXPECT_TRUE(hasIssue(interpret("simpleFoam", heatedPipe()).issues, Issue::Severity::Error, "has no solid regions"));
}

TEST_F(BlueprintInterpreterTest, ANewCollectionTypeNeedsNoCode) {
  // A test-only solver whose blueprint has species, each with a mass fraction
  QJsonObject root = QJsonDocument::fromJson(readFile(STORM_SOLVERS_DIR "/solvers.json")).object();
  QJsonArray solvers = root["solvers"].toArray();
  QJsonObject species = solvers[1].toObject();
  ASSERT_EQ(species["id"].toString(), QStringLiteral("simpleFoam"));
  species["id"] = "speciesTestFoam";
  species.remove("blueprintRef");
  const QJsonObject wallZeroGradient{{"allowed", QJsonArray{"zeroGradient"}}, {"default", "zeroGradient"}};
  species["blueprint"] = QJsonObject{
      {"regions", QJsonArray{QJsonObject{{"type", "fluid"}, {"min", 1}, {"max", 1},
                                         {"modules", QJsonArray{"incompressibleFlow", "turbulence", "rheology"}},
                                         {"materialKind", "incompressibleFluid"}}}},
      {"collections", QJsonObject{{"species", QJsonObject{
           {"scope", "region"}, {"min", 1}, {"max", QJsonValue::Null},
           {"fieldTemplates", QJsonArray{QJsonObject{
               {"name", "Y.${species}"}, {"kind", "scalar"}, {"dimensions", "[0 0 0 0 0 0 0]"},
               {"bcByRole", QJsonObject{{"inlet", QJsonObject{{"allowed", QJsonArray{"fixedValue"}}, {"default", "fixedValue"}}},
                                        {"outlet", wallZeroGradient}, {"wall", wallZeroGradient}}}}}}}}}},
      {"layout", "singleRegion"}};
  solvers.append(species);
  root["solvers"] = solvers;
  SolverRegistry registry;
  ASSERT_TRUE(registry.load(QJsonDocument(root).toJson())) << registry.errors().join('\n').toStdString();

  CaseSetup setup = pitzDaily("laminar");
  setup.tree.regions.first().collections["species"] = {"CH4", "O2"};
  const auto solver = registry.createSolver("speciesTestFoam", *m_adapter);
  const EffectiveCase effective = solver->interpret(setup);
  EXPECT_EQ(effective.regions.first().fieldNames(), (QStringList{"U", "p", "Y.CH4", "Y.O2"}));
  DictBuilder builder;
  ASSERT_FALSE(hasErrors(solver->generate(effective, builder)));
  EXPECT_EQ(entry(builder, "0/Y.CH4", {"boundaryField", "inlet"}, "type"), QStringLiteral("fixedValue"));
  EXPECT_EQ(entry(builder, "0/Y.O2", {"boundaryField", "upperWall"}, "type"), QStringLiteral("zeroGradient"));
  // Fewer than its minimum is an error, as for phases
  setup.tree.regions.first().collections.remove("species");
  EXPECT_TRUE(hasIssue(solver->interpret(setup).issues, Issue::Severity::Error, "species"));
}

TEST_F(BlueprintInterpreterTest, ProblemsOfTheCaseAreReported) {
  // No material
  CaseSetup noMaterial = pitzDaily("kOmegaSST");
  noMaterial.values.remove("regions/fluid/material");
  EXPECT_TRUE(hasIssue(interpret("simpleFoam", noMaterial).issues, Issue::Severity::Error, "has no material"));

  // A rotating zone needs a cell zone, from the mesh or a selector
  CaseSetup mrf = pitzDaily("kOmegaSST");
  mrf.tree.regions.first().collections["addons.MRF"] = {"rotor"};
  EXPECT_TRUE(hasIssue(interpret("simpleFoam", mrf).issues, Issue::Severity::Error, "needs a cell zone"));
  mrf.values.set("regions/fluid/addons.MRF/rotor/cellZone", "rotorZone");
  EXPECT_FALSE(hasIssue(interpret("simpleFoam", mrf).issues, Issue::Severity::Error, "needs a cell zone"));

  // Fixing velocity and pressure at one inlet
  CaseSetup overConstrained = pitzDaily("kOmegaSST");
  overConstrained.values.set("regions/fluid/patches/inlet/p/type", "fixedValue");
  EXPECT_TRUE(hasIssue(interpret("simpleFoam", overConstrained).issues, Issue::Severity::Warning, "over-constrains"));

  // No patch fixing the pressure
  CaseSetup closed = pitzDaily("kOmegaSST");
  setRole(closed, "fluid", "outlet", "wall");
  EXPECT_TRUE(hasIssue(interpret("simpleFoam", closed).issues, Issue::Severity::Warning, "pRefCell"));

  // A RANS wall function with an LES model
  CaseSetup les = pitzDaily("Smagorinsky");
  les.values.set("regions/fluid/patches/upperWall/nut/type", "nutkWallFunction");
  EXPECT_TRUE(hasIssue(interpret("pimpleFoam", les).issues, Issue::Severity::Error, "needs another turbulence model"));
  // Laminar flow has no turbulence fields, so a wall function set on one is dormant
  CaseSetup laminar = pitzDaily("laminar");
  laminar.values.set("regions/fluid/patches/upperWall/k/type", "kqRWallFunction");
  const EffectiveCase laminarCase = interpret("pimpleFoam", laminar);
  EXPECT_FALSE(laminarCase.applies("regions/fluid/patches/upperWall/k/type"));
  EXPECT_FALSE(hasErrors(laminarCase.issues));

  // A patch with no role
  CaseSetup unassigned = pitzDaily("kOmegaSST");
  unassigned.values.remove("regions/fluid/patches/outlet/role");
  EXPECT_TRUE(hasIssue(interpret("simpleFoam", unassigned).issues, Issue::Severity::Error, "has no role"));
}

TEST_F(BlueprintInterpreterTest, AVelocityInletPresetSetsEveryFieldTheRegionHas) {
  const SolverDefinition &simple = *m_registry.definition("simpleFoam");
  const BlueprintInterpreter interpreter(m_registry.catalog(), m_adapter.get());
  CaseSetup setup = pitzDaily("kOmegaSST");
  setRole(setup, "fluid", "inlet", "wall");
  ASSERT_FALSE(hasErrors(interpreter.applyPreset(simple, setup, "fluid", "inlet", "velocityInlet",
                                                 QJsonObject{{"mode", "velocity"}, {"velocity", QJsonArray{2, 0, 0}}})));
  const EffectivePatch inlet = interpreter.interpret(simple, setup).regions.first().patches.first();
  EXPECT_EQ(inlet.role, QStringLiteral("inlet"));
  EXPECT_EQ(inlet.bcs.value("U").type, QStringLiteral("fixedValue"));
  EXPECT_EQ(inlet.bcs.value("U").params.value("value").toArray(), (QJsonArray{2, 0, 0}));
  EXPECT_EQ(inlet.bcs.value("p").type, QStringLiteral("zeroGradient"));
  // The others take the inlet's defaults
  EXPECT_EQ(inlet.bcs.value("k").type, QStringLiteral("turbulentIntensityKineticEnergyInlet"));
  EXPECT_EQ(inlet.bcs.value("omega").type, QStringLiteral("turbulentMixingLengthFrequencyInlet"));
  EXPECT_EQ(inlet.bcs.value("nut").type, QStringLiteral("calculated"));
  EXPECT_EQ(setup.values.value("regions/fluid/patches/inlet/preset/kind").toString(), QStringLiteral("velocityInlet"));

  // A velocity inlet is given by its normal speed unless said otherwise
  CaseSetup normal = pitzDaily("kOmegaSST");
  ASSERT_FALSE(hasErrors(interpreter.applyPreset(simple, normal, "fluid", "inlet", "velocityInlet", {})));
  EXPECT_EQ(interpreter.interpret(simple, normal).regions.first().patches.first().bcs.value("U").type,
            QStringLiteral("surfaceNormalFixedValue"));

  // On laminar flow there are only U and p to set
  CaseSetup laminar = pitzDaily("laminar");
  ASSERT_FALSE(hasErrors(interpreter.applyPreset(simple, laminar, "fluid", "inlet", "velocityInlet",
                                                 QJsonObject{{"mode", "normalSpeed"}, {"amount", 3}})));
  const EffectivePatch laminarInlet = interpreter.interpret(simple, laminar).regions.first().patches.first();
  EXPECT_EQ(laminarInlet.bcs.keys(), (QStringList{"U", "p"}));
  EXPECT_EQ(laminarInlet.bcs.value("U").type, QStringLiteral("surfaceNormalFixedValue"));
  EXPECT_EQ(laminarInlet.bcs.value("U").params.value("speed").toDouble(), 3);
  // Fields it gains later take the role's default
  laminar.values.set("regions/fluid/modules/turbulence/model", "kEpsilon");
  EXPECT_EQ(interpreter.interpret(simple, laminar).regions.first().patches.first().bcs.value("epsilon").type,
            QStringLiteral("turbulentMixingLengthDissipationRateInlet"));
}
