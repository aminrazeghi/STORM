#include "SolverCases.h"

#include "cfdengine/CaseModel.h"
#include "cfdengine/solvers/SolverRegistry.h"

#include <QJsonArray>
#include <gtest/gtest.h>

using namespace cases;

TEST(CaseSetupTest, TheSetupIsSavedWithTheProjectDormantValuesIncluded) {
  CaseModel model;
  model.setup = damBreak();
  model.setup.materials.append({"Oil", "incompressibleFluid", QJsonObject{{"nu", 1e-4}, {"rho", 900}}});
  // A value no solver uses yet is kept like any other
  model.setup.values.set("regions/fluid/modules/warp/factor", 9);
  model.setup.pipeline.insert("setFields", "abc");
  QJsonObject obj;
  model.writeTo(obj);
  EXPECT_EQ(obj["physics"].toObject()["format"].toInt(), 3);
  const CaseModel loaded = CaseModel::fromJson(obj);
  EXPECT_TRUE(loaded.setup == model.setup);
  EXPECT_EQ(loaded.setup.values.value("regions/fluid/modules/warp/factor").toInt(), 9);
  EXPECT_EQ(loaded.setup.tree.regions.first().items("initialization"), QStringList{"damFill"});

  // A format-2 inlet keeps fixedValue, the inlet's default then, for every field it left
  // at its default; one it set stays
  QJsonObject format2 = model.setup.toJson();
  format2["format"] = 2;
  QJsonObject values = format2["values"].toObject();
  values["regions/fluid/patches/inlet/role"] = "inlet";
  values["regions/fluid/patches/inlet/k/type"] = "zeroGradient";
  format2["values"] = values;
  QJsonObject tree = format2["tree"].toObject();
  QJsonArray regions = tree["regions"].toArray();
  QJsonObject fluid = regions.first().toObject();
  fluid["patches"] = QJsonArray{"inlet"};
  regions[0] = fluid;
  tree["regions"] = regions;
  format2["tree"] = tree;
  const CaseSetup pinned = CaseSetup::fromJson(format2);
  EXPECT_EQ(pinned.values.value("regions/fluid/patches/inlet/U/type").toString(), QStringLiteral("fixedValue"));
  EXPECT_EQ(pinned.values.value("regions/fluid/patches/inlet/omega/type").toString(), QStringLiteral("fixedValue"));
  EXPECT_EQ(pinned.values.value("regions/fluid/patches/inlet/k/type").toString(), QStringLiteral("zeroGradient"));

  // A project from before physics has the one fluid region
  const CaseModel old = CaseModel::fromJson(QJsonObject{{"solver", "simpleFoam"}});
  ASSERT_EQ(old.setup.tree.regions.size(), 1);
  EXPECT_EQ(old.setup.tree.regions.first().type, QStringLiteral("fluid"));
}

TEST(CaseSetupTest, AFormatOneProjectMigrates) {
  // As version 1.1 saved it
  const QJsonObject physics{
      {"regions", QJsonArray{QJsonObject{
                      {"name", "region0"},
                      {"type", "fluid"},
                      {"values", QJsonObject{{"turbulence.model", "kEpsilon"},
                                             {"incompressibleFlow.nu", 2e-05},
                                             {"incompressibleFlow.inletVelocity", "(5 0 0)"},
                                             {"turbulence.k", 0.2}}},
                      {"patches", QJsonArray{QJsonObject{{"name", "in"}, {"type", "inlet"}},
                                             QJsonObject{{"name", "out"}, {"type", "outlet"}},
                                             QJsonObject{{"name", "sides"}, {"type", "empty"}},
                                             QJsonObject{{"name", "other"}, {"type", "patch"}}}}}}},
      {"controls", QJsonObject{{"endTime", 500}, {"processors", 4}}}};
  const CaseSetup setup = CaseSetup::fromJson(physics);
  ASSERT_EQ(setup.tree.regions.size(), 1);
  EXPECT_EQ(setup.tree.regions.first().name, QStringLiteral("region0"));
  EXPECT_EQ(setup.tree.regions.first().patches, (QStringList{"in", "out", "sides", "other"}));
  EXPECT_EQ(setup.values.value("regions/region0/modules/turbulence/model").toString(), QStringLiteral("kEpsilon"));
  EXPECT_EQ(setup.values.value("regions/region0/patches/in/role").toString(), QStringLiteral("inlet"));
  EXPECT_EQ(setup.values.value("regions/region0/patches/sides/role").toString(), QStringLiteral("empty"));
  EXPECT_FALSE(setup.values.contains("regions/region0/patches/other/role"));
  EXPECT_EQ(setup.values.value("regions/region0/patches/in/U/value").toObject().value("value").toArray(), (QJsonArray{5, 0, 0}));
  EXPECT_EQ(setup.values.value("regions/region0/initialFields/k").toDouble(), 0.2);
  EXPECT_EQ(setup.values.value("case/time/endTime").toInt(), 500);
  EXPECT_EQ(setup.values.value("case/run/processors").toInt(), 4);
  // ν moved to a material of the user's, with the value the case had
  EXPECT_EQ(setup.values.value("regions/region0/material").toString(), QStringLiteral("Fluid"));
  ASSERT_NE(setup.material("Fluid"), nullptr);
  EXPECT_EQ(setup.material("Fluid")->properties.value("nu").toDouble(), 2e-05);

  // And generates as before
  SolverRegistry registry;
  const auto adapter = esi();
  const auto solver = registry.createSolver("simpleFoam", *adapter);
  CaseSetup assigned = setup;
  setRole(assigned, "region0", "other", "wall");
  DictBuilder builder;
  ASSERT_FALSE(hasErrors(solver->generate(solver->interpret(assigned), builder)));
  EXPECT_EQ(entry(builder, "constant/transportProperties", {}, "nu"), QStringLiteral("2e-05"));
  EXPECT_EQ(entry(builder, "0/U", {"boundaryField", "in"}, "value"), QStringLiteral("uniform (5 0 0)"));
  EXPECT_EQ(entry(builder, "0/k", {}, "internalField"), QStringLiteral("uniform 0.2"));
}

TEST(CaseSetupTest, SwitchingSolversLosesNothing) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto interpret = [&](const QString &solver, const CaseSetup &setup) {
    return registry.createSolver(solver, *adapter)->interpret(setup);
  };
  // simpleFoam, with conditions and a turbulence model set
  CaseSetup setup = pitzDaily("kOmegaSST");
  setup.values.set("regions/fluid/patches/inlet/U/value", QJsonArray{3, 0, 0});
  setup.values.set("regions/fluid/patches/inlet/k/type", "turbulentIntensityKineticEnergyInlet");
  setup.values.set("regions/fluid/patches/inlet/k/intensity", 0.1);
  setup.values.set("regions/fluid/patches/outlet/p/value", 5);
  setup.values.set("regions/fluid/initialFields/omega", 300);
  const CaseSetup before = setup;
  const QStringList paths = setup.values.paths();
  const EffectiveCase simple = interpret("simpleFoam", setup);
  for (const QString &path : paths)
    EXPECT_TRUE(simple.applies(path)) << path.toStdString();

  // pimpleFoam has a place for every one of them
  const EffectiveCase pimple = interpret("pimpleFoam", setup);
  for (const QString &path : paths)
    EXPECT_TRUE(pimple.applies(path)) << path.toStdString();
  EXPECT_EQ(pimple.regions.first().patches.first().bcs.value("k").type, QStringLiteral("turbulentIntensityKineticEnergyInlet"));

  // interFoam has no single material, no p, and its phases are its own
  CaseSetup vof = setup;
  vof.tree.regions.first().collections["phases"] = {"water", "air"};
  vof.values.set("regions/fluid/phases/water/material", "Water");
  vof.values.set("regions/fluid/phases/air/material", "Air");
  const EffectiveCase inter = interpret("interFoam", vof);
  EXPECT_FALSE(inter.applies("regions/fluid/material"));
  EXPECT_FALSE(inter.applies("regions/fluid/patches/outlet/p/value"));
  EXPECT_TRUE(inter.applies("regions/fluid/patches/inlet/U/value"));
  EXPECT_TRUE(inter.applies("regions/fluid/modules/turbulence/model"));
  EXPECT_TRUE(inter.applies("regions/fluid/phases/water/material"));

  // Back to simpleFoam: the store never changed, and everything applies again
  EXPECT_TRUE(setup == before);
  const EffectiveCase again = interpret("simpleFoam", setup);
  for (const QString &path : paths)
    EXPECT_TRUE(again.applies(path)) << path.toStdString();
  const EffectivePatch inlet = again.regions.first().patches.first();
  EXPECT_EQ(inlet.bcs.value("U").params.value("value").toArray(), (QJsonArray{3, 0, 0}));
  EXPECT_EQ(inlet.bcs.value("k").params.value("intensity").toDouble(), 0.1);
  EXPECT_EQ(again.regions.first().field("omega")->internal.toDouble(), 300);

  // A model the solver cannot take is dormant, and comes back with a solver that can
  CaseSetup les = pitzDaily("Smagorinsky");
  EXPECT_FALSE(interpret("simpleFoam", les).applies("regions/fluid/modules/turbulence/model"));
  EXPECT_EQ(interpret("pimpleFoam", les).regions.first().option("turbulence", "model").toString(), QStringLiteral("Smagorinsky"));
}
