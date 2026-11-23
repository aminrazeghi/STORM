#include "cfdengine/PhysicsSetup.h"
#include "ProjectManager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <gtest/gtest.h>

class PhysicsSetupTest : public ::testing::Test {
protected:
  void SetUp() override { ASSERT_TRUE(m_project.newProject(m_dir.path(), "cavity", "")); }

  QTemporaryDir m_dir;
  ProjectManager m_project;
  PhysicsSetup m_setup{&m_project};
};

TEST_F(PhysicsSetupTest, ANewProjectHasNoSolverUntilOneIsChosen) {
  EXPECT_FALSE(m_setup.hasSolver());
  EXPECT_TRUE(m_setup.solverInfo().isEmpty());
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  EXPECT_TRUE(m_setup.hasSolver());
  EXPECT_FALSE(m_project.isModified());
  // Saved with the project
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  EXPECT_EQ(reopened.solver(), QStringLiteral("simpleFoam"));
}

TEST_F(PhysicsSetupTest, OnlyMainSolversOfTheRegistryCanBeChosen) {
  EXPECT_FALSE(m_setup.setSolver("warpFoam"));
  EXPECT_FALSE(m_setup.setSolver("potentialFoam"));
  EXPECT_FALSE(m_setup.hasSolver());
  ASSERT_TRUE(m_setup.setSolver("pimpleFoam"));
  ASSERT_TRUE(m_setup.setSolver(""));
  EXPECT_FALSE(m_setup.hasSolver());
}

TEST_F(PhysicsSetupTest, TheFacetsAreThoseThatNarrowTheChoice) {
  QStringList ids;
  for (const QVariant &facet : m_setup.facets())
    ids << facet.toMap().value("id").toString();
  EXPECT_EQ(ids, (QStringList{"domain", "compressibility", "speed", "time", "phases", "energy", "gravity", "regions"}));
  EXPECT_EQ(m_setup.solvers().size(), 18);
}

TEST_F(PhysicsSetupTest, SettingsTheSolverLacksAreDormantAndComeBack) {
  m_setup.setRegionValue("turbulence.model", "Smagorinsky");
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  EXPECT_EQ(m_setup.regionValues().value("turbulence.model").toString(), QStringLiteral("kOmegaSST"));
  EXPECT_TRUE(m_setup.isDormant("regions/fluid/modules/turbulence/model"));
  // icoFoam has no turbulence or viscosity model to choose, only ν
  ASSERT_TRUE(m_setup.setSolver("icoFoam"));
  EXPECT_FALSE(m_setup.regionValues().contains("turbulence.model"));
  EXPECT_TRUE(m_setup.solverInfo().value("turbulenceModels").toStringList().isEmpty());
  EXPECT_TRUE(m_setup.solverInfo().value("rheologyModels").toStringList().isEmpty());
  EXPECT_EQ(m_setup.solverInfo().value("modules").toStringList(), QStringList{"incompressibleFlow"});
  EXPECT_TRUE(m_setup.isDormant("regions/fluid/modules/turbulence/model"));
  EXPECT_TRUE(m_setup.regionValues().contains("incompressibleFlow.nu"));
  // The choice was kept, for a solver that has it
  ASSERT_TRUE(m_setup.setSolver("pimpleFoam"));
  EXPECT_EQ(m_setup.regionValues().value("turbulence.model").toString(), QStringLiteral("Smagorinsky"));
  EXPECT_FALSE(m_setup.isDormant("regions/fluid/modules/turbulence/model"));
  ASSERT_TRUE(m_setup.setSolver("laplacianFoam"));
  EXPECT_EQ(m_project.caseModel().setup.tree.regions.first().type, QStringLiteral("solid"));
}

TEST_F(PhysicsSetupTest, TheCaseIsReadAndWrittenByScope) {
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  // A starter material for the region, ν from it, and a copy of it when ν changes
  EXPECT_EQ(m_setup.value("regions/fluid/material").toString(), QStringLiteral("Air"));
  EXPECT_DOUBLE_EQ(m_setup.regionValues().value("incompressibleFlow.nu").toDouble(), 1.48e-05);
  m_setup.setRegionValue("incompressibleFlow.nu", 2e-05);
  EXPECT_EQ(m_setup.value("regions/fluid/material").toString(), QStringLiteral("Fluid"));
  EXPECT_DOUBLE_EQ(m_setup.regionValues().value("incompressibleFlow.nu").toDouble(), 2e-05);

  // Patches from the mesh, with their roles from their types
  m_setup.syncPatches({"inlet", "outlet", "walls", "sides"},
                      {{"inlet", "inlet"}, {"outlet", "outlet"}, {"walls", "wall"}, {"sides", "empty"}});
  EXPECT_EQ(m_setup.value("regions/fluid/patches/walls/role").toString(), QStringLiteral("wall"));
  EXPECT_EQ(m_setup.fields("regions/fluid"), (QStringList{"U", "p", "k", "omega", "nut"}));
  EXPECT_TRUE(m_setup.allowedBcs("regions/fluid/patches/walls", "k").contains("kqRWallFunction"));
  EXPECT_EQ(m_setup.value("regions/fluid/patches/walls/k/type").toString(), QStringLiteral("kqRWallFunction"));

  ASSERT_TRUE(m_setup.applyPreset("regions/fluid/patches/inlet", "velocityInlet", {{"mode", "velocity"}, {"velocity", QVariantList{4, 0, 0}}}));
  EXPECT_EQ(m_setup.value("regions/fluid/patches/inlet/U/value").toList(), (QVariantList{4, 0, 0}));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/patches/outlet/p/value", 3));
  EXPECT_EQ(m_setup.value("regions/fluid/patches/outlet/p/value").toInt(), 3);
  EXPECT_TRUE(m_setup.dormantPaths().isEmpty()) << m_setup.dormantPaths().join(' ').toStdString();
  bool errors = false;
  for (const QVariant &issue : m_setup.issues())
    errors = errors || issue.toMap().value("severity") == "error";
  EXPECT_FALSE(errors);

  // Items of a collection, such as phases, which only VoF uses
  EXPECT_TRUE(m_setup.addItem("regions/fluid/phases", "water"));
  EXPECT_FALSE(m_setup.addItem("regions/fluid/phases", "water"));
  EXPECT_FALSE(m_setup.addItem("regions/fluid/phases", "not a word"));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/phases/water/material", "Water"));
  EXPECT_TRUE(m_setup.isDormant("regions/fluid/phases/water/material"));
  EXPECT_TRUE(m_setup.removeItem("regions/fluid/phases", "water"));
  EXPECT_FALSE(m_project.caseModel().setup.values.contains("regions/fluid/phases/water/material"));

  // Saved with the project
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  EXPECT_TRUE(reopened.caseModel().setup == m_project.caseModel().setup);
}

TEST_F(PhysicsSetupTest, TheSolverSaysWhatItNeedsAndWhatIsNotReady) {
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  m_setup.setRegionValue("turbulence.model", "kEpsilon");
  QVariantMap info = m_setup.solverInfo();
  EXPECT_EQ(info.value("fields").toList().first().toMap().value("fields").toStringList(),
            (QStringList{"U", "p", "k", "epsilon", "nut"}));
  EXPECT_EQ(info.value("runSteps").toStringList(), QStringList{"simpleFoam"});
  EXPECT_TRUE(info.value("unfinished").toStringList().isEmpty());
  EXPECT_TRUE(info.value("modules").toStringList().contains("turbulence"));
  EXPECT_TRUE(m_setup.bcTypes("k").contains("kqRWallFunction"));

  ASSERT_TRUE(m_setup.setSolver("buoyantSimpleFoam"));
  info = m_setup.solverInfo();
  EXPECT_FALSE(info.value("unfinished").toStringList().isEmpty());
  EXPECT_TRUE(info.value("modules").toStringList().contains("gravity"));
  // ◐ non-Newtonian, which the adapter confirms
  EXPECT_TRUE(info.value("rheologyModels").toStringList().contains("powerLaw"));

  ASSERT_TRUE(m_setup.setSolver("chtMultiRegionSimpleFoam"));
  EXPECT_TRUE(m_setup.solverInfo().value("modules").toStringList().contains("solidEnergy"));
}

namespace {

QVariantMap find(const QVariantList &list, const QString &key, const QString &value) {
  for (const QVariant &item : list) {
    if (item.toMap().value(key).toString() == value)
      return item.toMap();
  }
  return {};
}

} // namespace

// The panels' view of a region: options, material, patches with their conditions, and
// the paths to write each to
TEST_F(PhysicsSetupTest, TheRegionViewHasEverySettingWithItsPath) {
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  m_setup.syncPatches({"inlet", "outlet", "walls"}, {{"inlet", "inlet"}, {"outlet", "outlet"}, {"walls", "wall"}});
  const QVariantMap view = m_setup.regionView();
  EXPECT_EQ(view.value("name").toString(), QStringLiteral("fluid"));

  const QVariantMap model = find(view.value("options").toList(), "key", "model");
  EXPECT_EQ(model.value("value").toString(), QStringLiteral("kOmegaSST"));
  EXPECT_EQ(model.value("path").toString(), QStringLiteral("regions/fluid/modules/turbulence/model"));
  // simpleFoam offers no LES
  QStringList models;
  for (const QVariant &value : model.value("enum").toList())
    models << value.toMap().value("value").toString();
  EXPECT_TRUE(models.contains("kEpsilon"));
  EXPECT_FALSE(models.contains("Smagorinsky"));

  const QVariantMap material = view.value("material").toMap();
  EXPECT_EQ(material.value("name").toString(), QStringLiteral("Air"));
  EXPECT_DOUBLE_EQ(find(material.value("properties").toList(), "key", "nu").value("value").toDouble(), 1.48e-05);

  const QVariantMap inlet = find(view.value("patches").toList(), "name", "inlet");
  EXPECT_EQ(inlet.value("role").toString(), QStringLiteral("inlet"));
  const QVariantMap velocity = find(inlet.value("conditions").toList(), "field", "U");
  // An inlet's velocity is its normal speed by default
  EXPECT_EQ(velocity.value("type").toString(), QStringLiteral("surfaceNormalFixedValue"));
  EXPECT_EQ(velocity.value("typePath").toString(), QStringLiteral("regions/fluid/patches/inlet/U/type"));
  const QVariantMap value = find(velocity.value("params").toList(), "key", "speed");
  EXPECT_EQ(value.value("path").toString(), QStringLiteral("regions/fluid/patches/inlet/U/speed"));
  EXPECT_DOUBLE_EQ(value.value("value").toDouble(), 10) << QJsonDocument::fromVariant(value).toJson().toStdString();

  // A condition changed through its path
  ASSERT_TRUE(m_setup.setValue(velocity.value("typePath").toString(), "flowRateInletVelocity"));
  const QVariantMap changed = find(find(m_setup.regionView().value("patches").toList(), "name", "inlet").value("conditions").toList(), "field", "U");
  EXPECT_EQ(changed.value("type").toString(), QStringLiteral("flowRateInletVelocity"));
  EXPECT_FALSE(find(changed.value("params").toList(), "key", "volumetricFlowRate").isEmpty());

  // Monitors: added as items, each with its settings
  const QVariantMap probes = view.value("addons").toMap().value("probes").toMap();
  EXPECT_TRUE(probes.value("available").toBool());
  ASSERT_TRUE(m_setup.addItem(probes.value("collection").toString(), "probes1"));
  const QVariantList instances = m_setup.regionView().value("addons").toMap().value("probes").toMap().value("instances").toList();
  ASSERT_EQ(instances.size(), 1);
  EXPECT_EQ(find(instances.first().toMap().value("params").toList(), "key", "points").value("path").toString(),
            QStringLiteral("regions/fluid/addons.probes/probes1/points"));
  // Pressure in Pa defaults to the material's density
  ASSERT_TRUE(m_setup.addItem("regions/fluid/addons.pressurePa", "pressurePa"));
  const QVariantMap pa = m_setup.regionView().value("addons").toMap().value("pressurePa").toMap();
  EXPECT_DOUBLE_EQ(find(pa.value("instances").toList().first().toMap().value("params").toList(), "key", "rhoInf").value("value").toDouble(), 1);
}

TEST_F(PhysicsSetupTest, TheNumericsViewOffersChoicesAndKeepsOverrides) {
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  m_setup.syncPatches({"inlet", "outlet", "walls"}, {{"inlet", "inlet"}, {"outlet", "outlet"}, {"walls", "wall"}});
  QVariantMap view = m_setup.numerics();
  EXPECT_EQ(view.value("algorithm").toString(), QStringLiteral("SIMPLE"));
  const QVariantMap div = find(view.value("schemes").toList(), "section", "divSchemes");
  const QVariantMap convection = find(div.value("entries").toList(), "key", "div(phi,U)");
  EXPECT_TRUE(convection.value("convection").toBool());
  // Bounded, as the case is steady, and for U
  EXPECT_FALSE(find(convection.value("choices").toList(), "value", "bounded Gauss linearUpwind grad(U)").isEmpty());
  ASSERT_TRUE(m_setup.setValue(convection.value("path").toString(), "bounded Gauss upwind"));

  const QVariantMap consistent = find(view.value("controls").toList(), "key", "consistent");
  EXPECT_TRUE(consistent.value("value").toBool());
  ASSERT_TRUE(m_setup.setValue(consistent.value("path").toString(), false));
  const QVariantMap pressure = find(view.value("solvers").toList(), "key", "p");
  EXPECT_TRUE(pressure.value("symmetric").toBool());
  EXPECT_EQ(pressure.value("preset").toString(), QStringLiteral("GAMG"));
  ASSERT_TRUE(m_setup.setLinearSolver("fluid", "p", "PCG"));
  EXPECT_FALSE(find(view.value("relaxation").toList(), "key", "U").isEmpty());
  EXPECT_FALSE(find(view.value("residuals").toList(), "key", "p").isEmpty());

  view = m_setup.numerics();
  const QVariantMap changed = find(find(view.value("schemes").toList(), "section", "divSchemes").value("entries").toList(), "key", "div(phi,U)");
  EXPECT_EQ(changed.value("text").toString(), QStringLiteral("bounded Gauss upwind"));
  EXPECT_TRUE(changed.value("overridden").toBool());
  EXPECT_FALSE(find(view.value("controls").toList(), "key", "consistent").value("value").toBool());
  EXPECT_EQ(find(view.value("solvers").toList(), "key", "p").value("preset").toString(), QStringLiteral("PCG"));

  // Laminar: no omega, and its override would be dormant
  ASSERT_TRUE(m_setup.setValue("regions/fluid/numerics/fvSchemes/divSchemes/div(phi,omega)", "bounded Gauss upwind"));
  m_setup.setRegionValue("turbulence.model", "laminar");
  EXPECT_TRUE(m_setup.numerics().value("dormant").toStringList().contains("fvSchemes/divSchemes/div(phi,omega)"));
}

TEST_F(PhysicsSetupTest, ChangingAStarterMaterialMakesItTheUsers) {
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  ASSERT_TRUE(m_setup.setMaterialProperty("regions/fluid", "rho", 1.2));
  const QVariantMap material = m_setup.regionView().value("material").toMap();
  EXPECT_EQ(material.value("name").toString(), QStringLiteral("AirCustom"));
  EXPECT_TRUE(material.value("user").toBool());
  EXPECT_DOUBLE_EQ(find(material.value("properties").toList(), "key", "rho").value("value").toDouble(), 1.2);
  // Its other properties came along
  EXPECT_DOUBLE_EQ(find(material.value("properties").toList(), "key", "nu").value("value").toDouble(), 1.48e-05);
  EXPECT_FALSE(find(m_setup.materials("incompressibleFluid"), "name", "AirCustom").isEmpty());
  EXPECT_EQ(m_setup.runControls().first().toMap().value("key").toString(), QStringLiteral("endTime"));
}

// The Run tab's controls say what controlDict gets: icoFoam and pisoFoam keep their time
// step, so they have no maximum Courant number; pimpleFoam starts from one and adjusts it.
// The Numerics tab's controls are the fork's block: ESI's PISO for icoFoam
TEST_F(PhysicsSetupTest, TransientSolversOfferTheirTimeStepAndAlgorithmControls) {
  const auto keys = [this] {
    QStringList list;
    for (const QVariant &control : m_setup.runControls())
      list << control.toMap().value("key").toString();
    return list;
  };
  ASSERT_TRUE(m_setup.setSolver("icoFoam"));
  m_setup.syncPatches({"movingWall", "fixedWalls"}, {{"movingWall", "wall"}, {"fixedWalls", "wall"}});
  EXPECT_EQ(keys(), (QStringList{"endTime", "deltaT", "writeInterval"}));
  EXPECT_EQ(find(m_setup.runControls(), "key", "deltaT").value("label").toString(), QStringLiteral("Time step"));
  EXPECT_TRUE(find(m_setup.runControls(), "key", "deltaT").value("description").toString().contains("keeps this step"));
  EXPECT_EQ(m_setup.solverInfo().value("timeStep").toString(), QStringLiteral("fixed"));
  QVariantMap view = m_setup.numerics();
  EXPECT_EQ(view.value("algorithm").toString(), QStringLiteral("PISO"));
  QStringList controls;
  for (const QVariant &control : view.value("controls").toList())
    controls << control.toMap().value("key").toString();
  EXPECT_EQ(controls, (QStringList{"nCorrectors", "nNonOrthogonalCorrectors"}));
  EXPECT_EQ(find(view.value("controls").toList(), "key", "nCorrectors").value("value").toInt(), 2);

  ASSERT_TRUE(m_setup.setSolver("pisoFoam"));
  EXPECT_EQ(keys(), (QStringList{"endTime", "deltaT", "writeInterval"}));
  EXPECT_EQ(m_setup.numerics().value("algorithm").toString(), QStringLiteral("PISO"));

  ASSERT_TRUE(m_setup.setSolver("pimpleFoam"));
  EXPECT_EQ(keys(), (QStringList{"endTime", "deltaT", "writeInterval", "maxCo"}));
  EXPECT_EQ(find(m_setup.runControls(), "key", "deltaT").value("label").toString(), QStringLiteral("Initial time step"));
  EXPECT_EQ(m_setup.solverInfo().value("timeStep").toString(), QStringLiteral("adjustable"));
  view = m_setup.numerics();
  EXPECT_EQ(view.value("algorithm").toString(), QStringLiteral("PIMPLE"));
  EXPECT_EQ(find(view.value("controls").toList(), "key", "nOuterCorrectors").value("value").toInt(), 1);

  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  EXPECT_TRUE(m_setup.solverInfo().value("timeStep").toString().isEmpty());
  // Every solver the registry offers is listed with its time step
  EXPECT_EQ(find(m_setup.solvers(), "id", "icoFoam").value("timeStep").toString(), QStringLiteral("fixed"));
  EXPECT_FALSE(find(m_setup.solvers(), "id", "icoFoam").value("hidden").toBool());
}

// QML writes through JSON: a QVariant made from a script's array loses its items
TEST_F(PhysicsSetupTest, ValuesWrittenAsJsonKeepTheirListsAndCanBeRemoved) {
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  m_setup.syncPatches({"inlet", "outlet"}, {{"inlet", "inlet"}, {"outlet", "outlet"}});
  ASSERT_TRUE(m_setup.setValueJson("regions/fluid/patches/inlet/U/value", "[3,0,0.5]"));
  EXPECT_EQ(m_project.caseModel().setup.values.value("regions/fluid/patches/inlet/U/value").toArray(), (QJsonArray{3, 0, 0.5}));
  ASSERT_TRUE(m_setup.setValueJson("regions/fluid/patches/inlet/U/type", "\"surfaceNormalFixedValue\""));
  ASSERT_TRUE(m_setup.setValueJson("regions/fluid/patches/inlet/U/speed", "4"));
  EXPECT_EQ(m_project.caseModel().setup.values.value("regions/fluid/patches/inlet/U/speed").toDouble(), 4);
  ASSERT_TRUE(m_setup.setValueJson("regions/fluid/patches/inlet/U/speed", ""));
  EXPECT_FALSE(m_project.caseModel().setup.values.contains("regions/fluid/patches/inlet/U/speed"));
  EXPECT_FALSE(m_setup.setValueJson("regions/fluid/patches/inlet/U/speed", "{broken"));
  EXPECT_FALSE(m_setup.setValueJson("elsewhere/x", "1"));
  ASSERT_TRUE(m_setup.applyPresetJson("regions/fluid/patches/inlet", "velocityInlet", "{\"mode\":\"velocity\",\"velocity\":[2,1,0]}"));
  EXPECT_EQ(m_project.caseModel().setup.values.value("regions/fluid/patches/inlet/U/value").toArray(), (QJsonArray{2, 1, 0}));

  // Each condition with a readable name, on the tab of its field's group
  const QVariantMap inlet = find(m_setup.regionView().value("patches").toList(), "name", "inlet");
  const QVariantMap k = find(inlet.value("conditions").toList(), "field", "k");
  EXPECT_EQ(k.value("group").toString(), QStringLiteral("turbulence"));
  EXPECT_EQ(find(inlet.value("conditions").toList(), "field", "U").value("typeLabel").toString(), QStringLiteral("Fixed Value"));
  EXPECT_EQ(inlet.value("conditions").toList().first().toMap().value("field").toString(), QStringLiteral("U"));
}

TEST_F(PhysicsSetupTest, FieldsAndTermsAreShownWithGreekLetters) {
  EXPECT_EQ(m_setup.symbol("epsilon"), QStringLiteral("ε"));
  EXPECT_EQ(m_setup.symbol("nut"), QStringLiteral("νt"));
  EXPECT_EQ(m_setup.symbol("alpha.water"), QStringLiteral("α.water"));
  EXPECT_EQ(m_setup.symbol("div(phi,omega)"), QStringLiteral("div(φ,ω)"));
  EXPECT_EQ(m_setup.symbol("\"(k|epsilon)\""), QStringLiteral("(k|ε)"));
  EXPECT_EQ(m_setup.symbol("p_rgh"), QStringLiteral("p_rgh"));

  // In the Boundary Conditions view: each condition's symbol, units on its values, and
  // nut computed from the others
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  m_setup.syncPatches({"inlet", "walls"}, {{"inlet", "inlet"}, {"walls", "wall"}});
  ASSERT_TRUE(m_setup.setValueJson("regions/fluid/patches/inlet/k/type", "\"uniformFixedValue\""));
  QVariantMap k;
  QVariantMap nut;
  for (const QVariant &patch : m_setup.regionView().value("patches").toList()) {
    if (patch.toMap().value("name") != "inlet")
      continue;
    for (const QVariant &condition : patch.toMap().value("conditions").toList()) {
      if (condition.toMap().value("field") == "k")
        k = condition.toMap();
      if (condition.toMap().value("field") == "nut")
        nut = condition.toMap();
    }
  }
  EXPECT_EQ(k.value("symbol").toString(), QStringLiteral("k"));
  EXPECT_FALSE(k.value("derived").toBool());
  EXPECT_TRUE(nut.value("derived").toBool());
  EXPECT_EQ(nut.value("symbol").toString(), QStringLiteral("νt"));
  const QVariantMap value = k.value("params").toList().first().toMap();
  EXPECT_EQ(value.value("unit").toString(), QStringLiteral("m²/s²"));
  EXPECT_DOUBLE_EQ(value.value("value").toDouble(), 0.01);
  QStringList choices;
  for (const QVariant &choice : k.value("choices").toList())
    choices << choice.toMap().value("label").toString();
  EXPECT_EQ(choices, (QStringList{"Turbulent Intensity Inlet", "Zero Gradient", "Fixed Value", "Uniform Fixed Value"}));
}

TEST_F(PhysicsSetupTest, AMassFlowInletIsAPreset) {
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  m_setup.syncPatches({"inlet"}, {{"inlet", "patch"}});
  ASSERT_TRUE(m_setup.applyPresetJson("regions/fluid/patches/inlet", "massFlowInlet", "{\"massFlowRate\": 2.5}"));
  EXPECT_EQ(m_setup.value("regions/fluid/patches/inlet/role").toString(), QStringLiteral("inlet"));
  EXPECT_EQ(m_setup.value("regions/fluid/patches/inlet/U/type").toString(), QStringLiteral("massFlowRateInletVelocity"));
  EXPECT_DOUBLE_EQ(m_setup.value("regions/fluid/patches/inlet/U/massFlowRate").toDouble(), 2.5);
}
