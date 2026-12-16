#include "SolverCases.h"

#include "cfdengine/DictRenderer.h"
#include "cfdengine/solvers/SolverRegistry.h"
#include "cfdengine/solvers/scope/ScopePath.h"

#include <gtest/gtest.h>

using namespace cases;

namespace {

QString numerics(const QString &path) { return ScopePath::region(QStringLiteral("fluid")) + QStringLiteral("/numerics/") + path; }

DictBuilder generated(const QString &solverId, const CaseSetup &setup, const IForkAdapter &adapter) {
  SolverRegistry registry;
  const auto solver = registry.createSolver(solverId, adapter);
  DictBuilder builder;
  const QList<Issue> issues = solver->generate(solver->interpret(setup), builder);
  EXPECT_FALSE(hasErrors(issues)) << (issues.isEmpty() ? std::string() : issues.first().message.toStdString());
  return builder;
}

} // namespace

TEST(NumericsOverridesTest, OverridesReplaceAddAndRemoveGeneratedEntries) {
  CaseSetup setup = pitzDaily("kOmegaSST");
  setup.values.set(numerics("fvSchemes/divSchemes/div(phi,U)"), "bounded Gauss upwind");
  setup.values.set(numerics("fvSolution/relaxationFactors/equations/U"), 0.7);
  setup.values.set(numerics("fvSolution/SIMPLE/consistent"), false);
  setup.values.set(numerics("fvSolution/SIMPLE/residualControl/p"), 1e-4);
  setup.values.set(numerics("fvSolution/solvers/p/solver"), "PCG");
  setup.values.set(numerics("fvSolution/solvers/p/smoother"), QJsonValue(QJsonValue::Null));
  setup.values.set(numerics("fvSolution/solvers/p/preconditioner"), "DIC");
  const DictBuilder builder = generated("simpleFoam", setup, *esi());
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,U)"), QStringLiteral("bounded Gauss upwind"));
  // Over what the algorithm sets itself, too
  EXPECT_EQ(entry(builder, "system/fvSolution", {"relaxationFactors", "equations"}, "U"), QStringLiteral("0.7"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "consistent"), QStringLiteral("no"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE", "residualControl"}, "p"), QStringLiteral("0.0001"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "p"}, "solver"), QStringLiteral("PCG"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "p"}, "preconditioner"), QStringLiteral("DIC"));
  EXPECT_FALSE(node(builder, "system/fvSolution", {"solvers", "p"})->contains("smoother"));
}

TEST(NumericsOverridesTest, AnOverrideWithNoPlaceStaysDormantUntilItHasOne) {
  CaseSetup setup = pitzDaily("kOmegaSST");
  setup.values.set(numerics("fvSchemes/divSchemes/div(phi,omega)"), "bounded Gauss upwind");
  // A dictionary simpleFoam does not write
  setup.values.set(numerics("fvSolution/PIMPLE/nOuterCorrectors"), 3);
  DictBuilder builder = generated("simpleFoam", setup, *esi());
  EXPECT_EQ(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,omega)"), QStringLiteral("bounded Gauss upwind"));
  EXPECT_EQ(node(builder, "system/fvSolution", {"PIMPLE"}), nullptr);

  // Laminar has no omega; the scheme waits, and comes back with k-omega SST
  setup.values.set(ScopePath::moduleOption("fluid", "turbulence", "model"), "laminar");
  builder = generated("simpleFoam", setup, *esi());
  EXPECT_TRUE(entry(builder, "system/fvSchemes", {"divSchemes"}, "div(phi,omega)").isEmpty());
  EXPECT_TRUE(setup.values.contains(numerics("fvSchemes/divSchemes/div(phi,omega)")));

  // pimpleFoam has a PIMPLE dictionary, and its Final solvers copy the overridden one
  setup.values.set(numerics("fvSolution/solvers/U/tolerance"), 1e-7);
  builder = generated("pimpleFoam", setup, *esi());
  EXPECT_EQ(entry(builder, "system/fvSolution", {"PIMPLE"}, "nOuterCorrectors"), QStringLiteral("3"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"solvers", "UFinal"}, "tolerance"), QStringLiteral("1e-07"));
}

TEST(NumericsOverridesTest, TheReferencePressureComesFromTheOperatingConditions) {
  CaseSetup setup = pitzDaily("laminar");
  // A closed domain: no patch fixes p
  setRole(setup, "fluid", "outlet", "wall");
  DictBuilder builder = generated("simpleFoam", setup, *esi());
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "pRefCell"), QStringLiteral("0"));
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "pRefValue"), QStringLiteral("0"));

  setup.values.set("regions/fluid/operating/pRefPoint", QJsonArray{0.1, 0, 0});
  setup.values.set("regions/fluid/operating/pRefValue", 5);
  builder = generated("simpleFoam", setup, *esi());
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "pRefPoint"), QStringLiteral("(0.1 0 0)"));
  EXPECT_TRUE(entry(builder, "system/fvSolution", {"SIMPLE"}, "pRefCell").isEmpty());
  EXPECT_EQ(entry(builder, "system/fvSolution", {"SIMPLE"}, "pRefValue"), QStringLiteral("5"));
  // The warning names where the level is set: the point, not a cell
  SolverRegistry registry;
  const auto adapter = esi();
  const QList<Issue> issues = registry.createSolver("simpleFoam", *adapter)->interpret(setup).issues;
  EXPECT_TRUE(std::any_of(issues.cbegin(), issues.cend(), [](const Issue &issue) { return issue.message.contains("set at a point (pRefPoint)"); }));
  EXPECT_FALSE(std::any_of(issues.cbegin(), issues.cend(), [](const Issue &issue) { return issue.message.contains("pRefCell"); }));
}

namespace {

CaseSetup withMonitors() {
  CaseSetup setup = pitzDaily("kEpsilon");
  RegionScope &region = setup.tree.regions.first();
  region.collections["addons.probes"] = {"probes1"};
  region.collections["addons.slice"] = {"midPlane"};
  region.collections["addons.forces"] = {"wallForces"};
  region.collections["addons.pressurePa"] = {"pressurePa"};
  setup.values.set("regions/fluid/addons.probes/probes1/points", QJsonArray{QJsonArray{0.1, 0, 0}, QJsonArray{0.2, 0, 0}});
  setup.values.set("regions/fluid/addons.slice/midPlane/normal", QJsonArray{0, 1, 0});
  setup.values.set("regions/fluid/addons.forces/wallForces/patches", QJsonArray{"upperWall", "lowerWall"});
  return setup;
}

} // namespace

TEST(NumericsOverridesTest, MonitorsAreFunctionObjectsInEachForksWords) {
  for (const auto &adapter : {esi(), foundation()}) {
    const bool onEsi = adapter->forkKey() == QLatin1String("esi");
    const DictBuilder builder = generated("simpleFoam", withMonitors(), *adapter);
    EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "probes1"}, "type"), QStringLiteral("probes"));
    EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "probes1"}, "probeLocations"), QStringLiteral("((0.1 0 0) (0.2 0 0))"));
    EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "probes1"}, "fields"), QStringLiteral("(p U)"));
    EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "wallForces"}, "patches"), QStringLiteral("(upperWall lowerWall)"));
    // The material's density, by default
    EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "wallForces"}, "rhoInf"), QStringLiteral("1"));
    EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "pressurePa"}, "rhoInf"), QStringLiteral("1"));
    // A list of surfaces, which both read
    const QString control = QString::fromUtf8(renderFoamDictionary(*builder.find("system/controlDict"))).simplified();
    EXPECT_TRUE(control.contains("surfaces ( midPlane {")) << control.toStdString();
    if (onEsi) {
      EXPECT_TRUE(control.contains("type cuttingPlane;"));
      EXPECT_TRUE(control.contains("pointAndNormalDict {")) << control.toStdString();
      EXPECT_TRUE(control.contains("normalVector (0 1 0);"));
      EXPECT_TRUE(control.contains("basePoint (0 0 0);"));
      EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "pressurePa"}, "mode"), QStringLiteral("static"));
      EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "pressurePa"}, "pRef"), QStringLiteral("0"));
    } else {
      EXPECT_TRUE(control.contains("type cutPlane;"));
      EXPECT_TRUE(control.contains("normal (0 1 0);")) << control.toStdString();
      EXPECT_EQ(entry(builder, "system/controlDict", {"functions", "pressurePa"}, "calcTotal"), QStringLiteral("no"));
      EXPECT_TRUE(entry(builder, "system/controlDict", {"functions", "pressurePa"}, "pRef").isEmpty());
    }
  }
  // Kinematic pressure only: interFoam's p is in Pa already
  CaseSetup dam = damBreak();
  dam.tree.regions.first().collections["addons.pressurePa"] = {"pressurePa"};
  const DictBuilder builder = generated("interFoam", dam, *esi());
  EXPECT_EQ(node(builder, "system/controlDict", {"functions", "pressurePa"}), nullptr);
}
