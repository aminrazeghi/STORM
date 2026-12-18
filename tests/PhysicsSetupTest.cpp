#include "cfdengine/PhysicsSetup.h"
#include "ProjectManager.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include <cmath>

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
  // Heat transfer comes before compressibility: whoever models natural convection would
  // otherwise answer "incompressible", and every incompressible solver is isothermal
  EXPECT_EQ(ids, (QStringList{"domain", "energy", "compressibility", "speed", "time", "phases", "gravity", "regions"}));
  EXPECT_EQ(m_setup.solvers().size(), 18);
}

// The wizard's walk (SolverWizard.qml): the first facet not answered with more than one
// answer left is the next question; the answers lead to a solver
TEST_F(PhysicsSetupTest, TheWizardAsksAboutHeatTransferAndLeadsToTheBuoyantSolvers) {
  // answers: facet → tag; a question it has no answer for is "not sure"
  const auto walk = [this](const QVariantMap &answers, QStringList *asked) {
    QStringList answered;
    QVariantMap selection;
    for (bool more = true; more;) {
      more = false;
      for (const QVariant &facet : m_setup.facets()) {
        const QString id = facet.toMap().value("id").toString();
        if (answered.contains(id) || m_setup.availableTagValues(id, selection).size() < 2)
          continue;
        *asked << id;
        answered << id;
        if (answers.contains(id))
          selection.insert(id, answers.value(id));
        more = true;
        break;
      }
    }
    return m_setup.resolveSolver(selection);
  };
  QStringList asked;
  QVariantMap result = walk({{"domain", "fluid"}, {"energy", "heat-transfer"}, {"speed", "low-mach"}, {"time", "steady"},
                             {"phases", "single-phase"}, {"gravity", "buoyant"}, {"regions", "single-region"}},
                            &asked);
  ASSERT_GE(asked.size(), 2);
  EXPECT_EQ(asked.mid(0, 2), (QStringList{"domain", "energy"}));
  // Every heat-transfer solver is compressible, so that question is not asked
  EXPECT_FALSE(asked.contains("compressibility")) << asked.join(' ').toStdString();
  EXPECT_EQ(result.value("solver").toString(), QStringLiteral("buoyantSimpleFoam")) << asked.join(' ').toStdString();

  asked.clear();
  result = walk({{"domain", "fluid"}, {"energy", "heat-transfer"}, {"speed", "low-mach"}, {"time", "transient"},
                 {"phases", "single-phase"}, {"gravity", "buoyant"}, {"regions", "single-region"}},
                &asked);
  EXPECT_EQ(result.value("solver").toString(), QStringLiteral("buoyantPimpleFoam")) << asked.join(' ').toStdString();

  // Isothermal: every such solver is incompressible, so the density is not asked either
  asked.clear();
  result = walk({{"domain", "fluid"}, {"energy", "isothermal"}, {"time", "steady"}, {"phases", "single-phase"}}, &asked);
  EXPECT_FALSE(asked.contains("compressibility"));
  EXPECT_EQ(result.value("solver").toString(), QStringLiteral("simpleFoam")) << asked.join(' ').toStdString();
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

namespace {
QStringList sorted(QStringList list) {
  list.sort();
  return list;
}
} // namespace

// A solid: its patches walls, its presets temperatures, and its material's diffusivity
TEST_F(PhysicsSetupTest, ASolidsPatchesAreWallsWithTemperaturePresets) {
  ASSERT_TRUE(m_setup.setSolver("laplacianFoam"));
  const QString region = m_project.caseModel().setup.tree.regions.first().name;
  // An imported mesh's patches are plain patches; a 2D case's empty sides stay so
  m_setup.syncPatches({"bore", "rim", "sides"}, {{"bore", "patch"}, {"rim", "wall"}, {"sides", "empty"}});
  EXPECT_EQ(m_setup.value("regions/" + region + "/patches/bore/role").toString(), "wall");
  EXPECT_EQ(m_setup.value("regions/" + region + "/patches/rim/role").toString(), "wall");
  EXPECT_EQ(m_setup.value("regions/" + region + "/patches/sides/role").toString(), "empty");

  const QVariantMap view = m_setup.regionView();
  QStringList presets;
  for (const QVariant &preset : view.value("presets").toList())
    presets << preset.toMap().value("id").toString();
  EXPECT_EQ(sorted(presets), (QStringList{"fixedTemperature", "insulated", "temperatureGradient"}));
  EXPECT_EQ(view.value("roles").toStringList().first(), "wall");
  EXPECT_FALSE(view.value("roles").toStringList().contains("inlet"));
  // It solves T with DT, so a power has nowhere to go
  EXPECT_FALSE(view.value("addons").toMap().value("heatSource").toMap().value("available").toBool());
  // The starter solid, aluminium: 200 / (2700 × 900)
  EXPECT_NEAR(view.value("thermalDiffusivity").toDouble(), 200.0 / (2700 * 900), 1e-12);

  ASSERT_TRUE(m_setup.applyPreset("regions/" + region + "/patches/bore", "fixedTemperature", {{"temperature", 573}}));
  EXPECT_EQ(m_setup.value("regions/" + region + "/patches/bore/T/type").toString(), "fixedValue");
  EXPECT_EQ(m_setup.value("regions/" + region + "/patches/bore/T/value").toDouble(), 573);
  ASSERT_TRUE(m_setup.applyPreset("regions/" + region + "/patches/rim", "insulated", {}));
  EXPECT_EQ(m_setup.value("regions/" + region + "/patches/rim/T/type").toString(), "zeroGradient");
  bool errors = false;
  for (const QVariant &issue : m_setup.issues())
    errors = errors || issue.toMap().value("severity") == "error";
  EXPECT_FALSE(errors);

  // A fluid's presets are a fluid's
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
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

TEST_F(PhysicsSetupTest, APatchRenamedInTheMeshKeepsItsSettingsAndMonitors) {
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  m_setup.syncPatches({"patch0", "outlet", "walls"}, {{"patch0", "patch"}, {"outlet", "outlet"}, {"walls", "wall"}});
  ASSERT_TRUE(m_setup.applyPreset("regions/fluid/patches/patch0", "velocityInlet", {{"mode", "velocity"}, {"velocity", QVariantList{4, 0, 0}}}));
  ASSERT_TRUE(m_setup.addItem("regions/fluid/addons.forces", "drag"));
  ASSERT_TRUE(m_setup.setValueJson("regions/fluid/addons.forces/drag/patches", R"(["patch0", "walls"])"));
  // Stale settings of an earlier patch of the new name are replaced
  ASSERT_TRUE(m_setup.setValue("regions/fluid/patches/inlet/role", "wall"));

  m_setup.followPatchRename({}, "patch0", "inlet");
  EXPECT_EQ(m_setup.value("regions/fluid/patches/inlet/role").toString(), QStringLiteral("inlet"));
  EXPECT_EQ(m_setup.value("regions/fluid/patches/inlet/U/value").toList(), (QVariantList{4, 0, 0}));
  EXPECT_EQ(m_setup.value("regions/fluid/addons.forces/drag/patches").toList(), (QVariantList{"inlet", "walls"}));
  EXPECT_EQ(m_project.caseModel().setup.tree.regions.first().patches, (QStringList{"inlet", "outlet", "walls"}));
  // The old name's stay, dormant, for an undo that brings it back
  EXPECT_TRUE(m_setup.isDormant("regions/fluid/patches/patch0/role"));
  EXPECT_EQ(m_project.caseModel().setup.values.value("regions/fluid/patches/patch0/role").toString(), QStringLiteral("inlet"));
  // The mesh's patches read again keep the role it was given
  m_setup.syncPatches({"inlet", "outlet", "walls"}, {{"inlet", "patch"}, {"outlet", "outlet"}, {"walls", "wall"}});
  EXPECT_EQ(m_setup.value("regions/fluid/patches/inlet/role").toString(), QStringLiteral("inlet"));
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
  EXPECT_TRUE(info.value("unfinished").toStringList().isEmpty()) << info.value("unfinished").toStringList().join(", ").toStdString();
  EXPECT_TRUE(info.value("modules").toStringList().contains("gravity"));
  ASSERT_TRUE(m_setup.setSolver("rhoSimpleFoam"));
  EXPECT_FALSE(m_setup.solverInfo().value("unfinished").toStringList().isEmpty());
  ASSERT_TRUE(m_setup.setSolver("buoyantSimpleFoam"));
  info = m_setup.solverInfo();
  // ◐ non-Newtonian, which the adapter confirms
  EXPECT_TRUE(info.value("rheologyModels").toStringList().contains("powerLaw"));

  ASSERT_TRUE(m_setup.setSolver("chtMultiRegionSimpleFoam"));
  EXPECT_TRUE(m_setup.solverInfo().value("modules").toStringList().contains("solidThermo"));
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

// Initial Conditions offers potential flow where potentialFoam fits the solver, off at first
TEST_F(PhysicsSetupTest, PotentialFlowIsOfferedToTheSolversItFits) {
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  QVariantMap init = m_setup.regionView().value("flowInitialization").toMap();
  EXPECT_EQ(init.value("solver").toString(), QStringLiteral("potentialFoam"));
  EXPECT_FALSE(init.value("value").toBool());
  EXPECT_EQ(init.value("correctors").toMap().value("value").toInt(), 10);
  ASSERT_TRUE(m_setup.setValueJson(init.value("path").toString(), "true"));
  ASSERT_TRUE(m_setup.setValueJson("case/run/potentialFlowCorrectors", "4"));
  init = m_setup.regionView().value("flowInitialization").toMap();
  EXPECT_TRUE(init.value("value").toBool());
  EXPECT_EQ(init.value("correctors").toMap().value("value").toInt(), 4);
  ASSERT_TRUE(m_setup.setValueJson("case/run/initializeFlow", "null"));
  EXPECT_FALSE(m_setup.regionView().value("flowInitialization").toMap().value("value").toBool());
  ASSERT_TRUE(m_setup.setSolver("interFoam"));
  EXPECT_TRUE(m_setup.regionView().value("flowInitialization").toMap().isEmpty());
}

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
  const QVariantMap flowRate = find(changed.value("params").toList(), "key", "volumetricFlowRate");
  EXPECT_FALSE(flowRate.isEmpty());
  // A number, not a vector of U: its unit is its own
  EXPECT_TRUE(flowRate.value("scalar").toBool());
  EXPECT_EQ(flowRate.value("unit").toString(), QStringLiteral("m³/s"));
  EXPECT_FALSE(find(velocity.value("params").toList(), "key", "speed").value("scalar").toBool());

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
  EXPECT_EQ(material.value("name").toString(), QStringLiteral("Air (custom)"));
  EXPECT_TRUE(material.value("user").toBool());
  EXPECT_DOUBLE_EQ(find(material.value("properties").toList(), "key", "rho").value("value").toDouble(), 1.2);
  // Its other properties came along
  EXPECT_DOUBLE_EQ(find(material.value("properties").toList(), "key", "nu").value("value").toDouble(), 1.48e-05);
  EXPECT_FALSE(find(m_setup.materials("incompressibleFluid"), "name", "Air (custom)").isEmpty());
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

// A buoyant solver's panels: the density decides which of the material's properties show,
// p_rgh is not a starting value of its own, the operating pressure and presets are
// absolute, and the numerics and run controls follow steady SIMPLE or transient PIMPLE
TEST_F(PhysicsSetupTest, BuoyantSolversShowWhatTheirThermophysicsReads) {
  const auto propertyKeys = [this] {
    QStringList keys;
    for (const QVariant &property : m_setup.regionView().value("material").toMap().value("properties").toList())
      keys << property.toMap().value("key").toString();
    return keys;
  };
  ASSERT_TRUE(m_setup.setSolver("buoyantSimpleFoam"));
  m_setup.syncPatches({"floor", "ceiling", "outlet"}, {{"floor", "wall"}, {"ceiling", "wall"}, {"outlet", "patch"}});
  QVariantMap view = m_setup.regionView();
  EXPECT_EQ(view.value("materialKind").toString(), QStringLiteral("thermoFluid"));
  EXPECT_EQ(view.value("material").toMap().value("name").toString(), QStringLiteral("Air"));
  EXPECT_EQ(find(view.value("options").toList(), "key", "equationOfState").value("value").toString(), QStringLiteral("perfectGas"));
  EXPECT_EQ(propertyKeys(), (QStringList{"molWeight", "Cp", "mu", "Pr", "Hf"}));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/modules/compressibleFlow/equationOfState", "Boussinesq"));
  EXPECT_EQ(propertyKeys(), (QStringList{"molWeight", "Cp", "mu", "Pr", "Hf", "rho0", "T0", "beta"}));

  // p_rgh starts from p, so it is not offered as a starting value
  view = m_setup.regionView();
  EXPECT_EQ(find(view.value("fields").toList(), "name", "p_rgh").value("initialFrom").toString(), QStringLiteral("p"));
  EXPECT_TRUE(find(view.value("fields").toList(), "name", "T").value("initialFrom").toString().isEmpty());
  EXPECT_EQ(find(view.value("fields").toList(), "name", "p").value("label").toString(), QStringLiteral("Absolute pressure"));
  // A closed room's pressure level is the absolute p at the reference cell
  EXPECT_DOUBLE_EQ(view.value("operating").toMap().value("pRefValue").toDouble(), 100000);
  EXPECT_DOUBLE_EQ(find(find(view.value("presets").toList(), "id", "pressureOutlet").value("inputs").toList(), "key", "pressure")
                       .value("default")
                       .toDouble(),
                   100000);
  // Calculated, besides the constraint types every field takes
  EXPECT_TRUE(m_setup.bcTypes("p").contains("calculated"));
  for (const char *solved : {"fixedValue", "totalPressure", "zeroGradient"})
    EXPECT_FALSE(m_setup.bcTypes("p").contains(solved)) << solved;

  // Steady: SIMPLE without SIMPLEC, h for T, and iterations
  QVariantMap numerics = m_setup.numerics();
  EXPECT_EQ(numerics.value("algorithm").toString(), QStringLiteral("SIMPLE"));
  EXPECT_TRUE(find(numerics.value("controls").toList(), "key", "consistent").isEmpty());
  QStringList solvers;
  for (const QVariant &solver : numerics.value("solvers").toList())
    solvers << solver.toMap().value("key").toString();
  EXPECT_TRUE(solvers.contains("h")) << solvers.join(' ').toStdString();
  EXPECT_FALSE(solvers.contains("T"));
  EXPECT_TRUE(find(m_setup.runControls(), "key", "maxCo").isEmpty());
  EXPECT_TRUE(m_setup.solverInfo().value("timeStep").toString().isEmpty());

  // Transient: PIMPLE, and a time step by the Courant number
  ASSERT_TRUE(m_setup.setSolver("buoyantPimpleFoam"));
  numerics = m_setup.numerics();
  EXPECT_EQ(numerics.value("algorithm").toString(), QStringLiteral("PIMPLE"));
  EXPECT_TRUE(find(numerics.value("controls").toList(), "key", "momentumPredictor").value("value").toBool());
  EXPECT_FALSE(find(m_setup.runControls(), "key", "maxCo").isEmpty());
  EXPECT_EQ(m_setup.solverInfo().value("timeStep").toString(), QStringLiteral("adjustable"));
  EXPECT_TRUE(m_setup.solverInfo().value("unfinished").toStringList().isEmpty());
}

// The phases panel: the order is the solver's and can be changed, interFoam solves the
// first's fraction and the second is its complement, multiphaseInterFoam solves each;
// a removed phase takes its pairs' settings with it; an STL for selectors is copied into
// geometry/ under a name OpenFOAM reads
TEST_F(PhysicsSetupTest, PhasesHaveAnOrderAndSaySolvedOrComplement) {
  ASSERT_TRUE(m_setup.setSolver("interFoam"));
  const QString phases = "regions/fluid/phases";
  ASSERT_TRUE(m_setup.addItem(phases, "water"));
  ASSERT_TRUE(m_setup.addItem(phases, "air"));
  const auto items = [this] {
    return m_setup.regionView().value("collections").toList().first().toMap().value("items").toList();
  };
  EXPECT_EQ(items()[0].toMap().value("fraction").toString(), QStringLiteral("alpha.water"));
  EXPECT_TRUE(items()[1].toMap().value("fraction").toString().isEmpty());
  EXPECT_EQ(items()[1].toMap().value("complementOf").toString(), QStringLiteral("alpha.water"));
  EXPECT_EQ(m_setup.regionView().value("collections").toList().first().toMap().value("max").toInt(), 2);

  ASSERT_TRUE(m_setup.setValue("regions/fluid/phases/water/material", "Water"));
  ASSERT_TRUE(m_setup.moveItem(phases, "air", 0));
  EXPECT_EQ(items()[0].toMap().value("name").toString(), QStringLiteral("air"));
  EXPECT_EQ(items()[0].toMap().value("fraction").toString(), QStringLiteral("alpha.air"));
  // Settings are by name, so the material moved with its phase
  EXPECT_EQ(items()[1].toMap().value("material").toString(), QStringLiteral("Water"));
  EXPECT_FALSE(m_setup.moveItem(phases, "air", 5));
  EXPECT_FALSE(m_setup.moveItem(phases, "oil", 0));

  ASSERT_TRUE(m_setup.setSolver("multiphaseInterFoam"));
  ASSERT_TRUE(m_setup.addItem(phases, "oil"));
  for (const QVariant &item : items())
    EXPECT_EQ(item.toMap().value("fraction").toString(), "alpha." + item.toMap().value("name").toString());
  EXPECT_EQ(m_setup.regionView().value("collections").toList().first().toMap().value("max").toInt(), -1);
  ASSERT_TRUE(m_setup.setValue("regions/fluid/pairs/phases/oil+water/sigma", 0.03));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/pairs/phases/air+water/sigma", 0.07));
  ASSERT_TRUE(m_setup.removeItem(phases, "oil"));
  EXPECT_FALSE(m_project.caseModel().setup.values.contains("regions/fluid/pairs/phases/oil+water/sigma"));
  EXPECT_TRUE(m_project.caseModel().setup.values.contains("regions/fluid/pairs/phases/air+water/sigma"));

  QTemporaryDir source;
  const QString stl = source.filePath("my tank.stl");
  QFile file(stl);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write("solid t\nendsolid t\n");
  file.close();
  EXPECT_EQ(m_setup.importSelectorSurface(stl), QStringLiteral("my_tank"));
  EXPECT_TRUE(QFile::exists(QDir(m_project.projectDirectory()).filePath("geometry/my_tank.stl")));
  EXPECT_TRUE(m_setup.selectorSurfaces().contains("my_tank"));
  // Another file of that name does not replace it
  EXPECT_EQ(m_setup.importSelectorSurface(stl), QStringLiteral("my_tank2"));
}

// What the viewport draws of a setFields region, and what dragging its arrows makes of it
// Postprocessing draws a fraction from the other phase's colour to its own: a material's
// colour where the catalog has one, else one of a palette no other phase has
TEST_F(PhysicsSetupTest, EachFractionIsDrawnInItsPhasesColours) {
  ASSERT_TRUE(m_setup.setSolver("interFoam"));
  const QString phases = "regions/fluid/phases";
  ASSERT_TRUE(m_setup.addItem(phases, "water"));
  ASSERT_TRUE(m_setup.addItem(phases, "air"));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/phases/water/material", "Water"));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/phases/air/material", "Air"));
  QVariantMap colours = m_setup.phaseColours();
  // interFoam solves alpha.water alone: 0 is air's, 1 water's
  ASSERT_EQ(colours.size(), 1);
  EXPECT_EQ(colours.value("alpha.water").toStringList(), (QStringList{"#dfe6ee", "#1f6fd1"}));

  ASSERT_TRUE(m_setup.setSolver("multiphaseInterFoam"));
  ASSERT_TRUE(m_setup.addItem(phases, "oil"));
  colours = m_setup.phaseColours();
  ASSERT_EQ(colours.size(), 3);
  const QStringList oil = colours.value("alpha.oil").toStringList();
  ASSERT_EQ(oil.size(), 2);
  // Oil, last, against the first phase, water; its own colour none of the others'
  EXPECT_EQ(oil[0], QStringLiteral("#1f6fd1"));
  EXPECT_NE(oil[1], QStringLiteral("#1f6fd1"));
  EXPECT_NE(oil[1], QStringLiteral("#dfe6ee"));
  // Air against the last phase, oil
  EXPECT_EQ(colours.value("alpha.air").toStringList(), (QStringList{oil[1], "#dfe6ee"}));
}

// Each setFields region is drawn, and its card marked, in its main phase's colour: the
// largest fraction there, one it does not set at its starting value, interFoam's unsolved
// phase 1 less the other
TEST_F(PhysicsSetupTest, EachSetFieldsRegionHasItsMainPhasesColour) {
  ASSERT_TRUE(m_setup.setSolver("multiphaseInterFoam"));
  const QString phases = "regions/fluid/phases";
  for (const char *phase : {"water", "oil", "air"})
    ASSERT_TRUE(m_setup.addItem(phases, phase));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/phases/water/material", "Water"));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/phases/air/material", "Air"));
  const QString items = "regions/fluid/initialization";
  ASSERT_TRUE(m_setup.addItem(items, "waterColumn"));
  ASSERT_TRUE(m_setup.addItem(items, "oilColumn"));
  ASSERT_TRUE(m_setup.setValueJson(items + "/waterColumn/values/alpha.water", "1"));
  ASSERT_TRUE(m_setup.setValueJson(items + "/waterColumn/values/alpha.air", "0"));
  ASSERT_TRUE(m_setup.setValueJson(items + "/oilColumn/values/alpha.oil", "1"));
  ASSERT_TRUE(m_setup.setValueJson(items + "/oilColumn/values/alpha.air", "0"));

  QMap<QString, QString> phaseColour;
  for (const QVariant &phase : m_setup.phaseList())
    phaseColour.insert(phase.toMap().value("name").toString(), phase.toMap().value("colour").toString());
  const auto regions = [this] {
    QMap<QString, QVariantMap> found;
    for (const QVariant &item : m_setup.regionView().value("initialization").toList())
      found.insert(item.toMap().value("name").toString(), item.toMap());
    return found;
  };
  QMap<QString, QVariantMap> found = regions();
  ASSERT_EQ(found.size(), 2);
  EXPECT_EQ(found["waterColumn"].value("phase").toString(), QStringLiteral("water"));
  EXPECT_EQ(found["waterColumn"].value("colour").toString(), QStringLiteral("#1f6fd1"));
  EXPECT_EQ(found["oilColumn"].value("phase").toString(), QStringLiteral("oil"));
  EXPECT_EQ(found["oilColumn"].value("colour").toString(), phaseColour.value("oil"));
  EXPECT_NE(found["oilColumn"].value("colour"), found["waterColumn"].value("colour"));

  // interFoam: a region setting α.water to 0 is air's
  ASSERT_TRUE(m_setup.removeItem(phases, "oil"));
  ASSERT_TRUE(m_setup.setSolver("interFoam"));
  ASSERT_TRUE(m_setup.setValueJson(items + "/oilColumn/values/alpha.water", "0"));
  found = regions();
  EXPECT_EQ(found["waterColumn"].value("phase").toString(), QStringLiteral("water"));
  EXPECT_EQ(found["oilColumn"].value("phase").toString(), QStringLiteral("air"));
  EXPECT_EQ(found["oilColumn"].value("colour").toString(), QStringLiteral("#dfe6ee"));
}

// A phase setting offers the phases by name, its value their fraction: the refinement and
// the interface height only those solved (not interFoam's air), the Phase Inlet every one
TEST_F(PhysicsSetupTest, APhaseSettingOffersThePhases) {
  ASSERT_TRUE(m_setup.setSolver("interFoam"));
  const QString phases = "regions/fluid/phases";
  ASSERT_TRUE(m_setup.addItem(phases, "water"));
  ASSERT_TRUE(m_setup.addItem(phases, "air"));
  const auto labels = [](const QVariantMap &param) {
    QStringList list;
    for (const QVariant &choice : param.value("choices").toList())
      list << choice.toMap().value("label").toString() + "=" + choice.toMap().value("value").toString();
    return list;
  };
  const auto find = [](const QVariantList &list, const QString &key) {
    for (const QVariant &item : list) {
      if (item.toMap().value("key").toString() == key)
        return item.toMap();
    }
    return QVariantMap{};
  };
  QVariantMap view = m_setup.regionView("fluid");
  QVariantMap refine = find(view.value("options").toList(), "refinePhase");
  EXPECT_EQ(labels(refine), (QStringList{"water=alpha.water"}));
  EXPECT_EQ(refine.value("value").toString(), "alpha.water");
  QVariantMap inlet;
  for (const QVariant &preset : view.value("presets").toList()) {
    if (preset.toMap().value("id").toString() == "phaseInlet")
      inlet = find(preset.toMap().value("inputs").toList(), "phase");
  }
  EXPECT_EQ(labels(inlet), (QStringList{"water=alpha.water", "air=alpha.air"}));
  EXPECT_EQ(inlet.value("default").toString(), "alpha.water");

  ASSERT_TRUE(m_setup.setSolver("multiphaseInterFoam"));
  ASSERT_TRUE(m_setup.addItem(phases, "oil"));
  view = m_setup.regionView("fluid");
  EXPECT_EQ(labels(find(view.value("options").toList(), "refinePhase")),
            (QStringList{"water=alpha.water", "air=alpha.air", "oil=alpha.oil"}));
}

TEST_F(PhysicsSetupTest, ARegionIsDrawnWithItsArrowsAndDraggingThemChangesIt) {
  const QVariantMap box = m_setup.selectorScene(R"({"type":"box","min":[0,0,0],"max":[1,2,3]})");
  EXPECT_EQ(box.value("type").toString(), "box");
  const QVariantList handles = box.value("handles").toList();
  ASSERT_EQ(handles.size(), 9);
  EXPECT_EQ(handles[1].toMap().value("origin").toList(), (QVariantList{1.0, 1.0, 1.5}));
  EXPECT_EQ(handles[1].toMap().value("role").toString(), "resize");
  const QJsonObject grown = QJsonDocument::fromJson(m_setup.dragSelector(R"({"type":"box","min":[0,0,0],"max":[1,2,3]})", 1, 0.5).toUtf8()).object();
  EXPECT_EQ(grown.value("max").toArray(), (QJsonArray{1.5, 2, 3}));
  // Nothing to draw for a shape that selects nothing, or what has no shape
  EXPECT_TRUE(m_setup.selectorScene(R"({"type":"sphere","centre":[0,0,0],"radius":0})").isEmpty());
  EXPECT_TRUE(m_setup.selectorScene(R"({"type":"everything"})").isEmpty());

  // An STL of the project, with where its file has it, and scaled about its middle
  const QString geometry = QDir(m_project.projectDirectory()).filePath("geometry");
  QDir().mkpath(geometry);
  QFile file(QDir(geometry).filePath("tank.stl"));
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write("solid t\n facet normal 0 0 1\n  outer loop\n   vertex 0 0 0\n   vertex 2 0 0\n   vertex 0 2 0\n  endloop\n endfacet\nendsolid t\n");
  file.close();
  const QString surface = R"({"type":"surface","geometry":"tank","side":"inside","outsidePoint":[5,5,5]})";
  const QVariantMap scene = m_setup.selectorScene(surface);
  EXPECT_EQ(scene.value("stl").toString(), QDir(geometry).filePath("tank.stl"));
  EXPECT_EQ(scene.value("stlCentre").toList(), (QVariantList{1.0, 1.0, 0.0}));
  EXPECT_EQ(scene.value("handles").toList().size(), 7);
  // The scale's arrow moves by half the diagonal (sqrt 2) per unit of scale
  const QJsonObject scaled = QJsonDocument::fromJson(m_setup.dragSelector(surface, 3, std::sqrt(2.0)).toUtf8()).object();
  EXPECT_NEAR(scaled.value("scale").toDouble(), 2, 1e-12);
  EXPECT_TRUE(m_setup.selectorScene(R"({"type":"surface","geometry":"lake","side":"inside","outsidePoint":[5,5,5]})").isEmpty());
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

// A split mesh's regions become the case's: each with its patches, roles from the STLs'
// patch types or the mesh's (a solid's walls), interfaces left to couple, starter materials
// of each kind, and the panels on the region chosen
TEST_F(PhysicsSetupTest, ASplitMeshsRegionsAreTheCasesRegions) {
  ASSERT_TRUE(m_setup.setSolver("chtMultiRegionSimpleFoam"));
  const QVariantList regions{
      QVariantMap{{"name", "water"}, {"type", "fluid"},
                  {"patches", QStringList{"inlet", "outlet", "shell", "water_to_tubes"}},
                  {"patchTypes", QVariantMap{{"inlet", "patch"}, {"outlet", "patch"}, {"shell", "wall"}, {"water_to_tubes", "mappedWall"}}}},
      QVariantMap{{"name", "tubes"}, {"type", "solid"},
                  {"patches", QStringList{"ends", "tubes_to_water"}},
                  {"patchTypes", QVariantMap{{"ends", "patch"}, {"tubes_to_water", "mappedWall"}}}}};
  m_setup.syncRegions(regions, {{"inlet", "inlet"}, {"outlet", "outlet"}});
  const QVariantList listed = m_setup.regions();
  ASSERT_EQ(listed.size(), 2);
  EXPECT_EQ(listed[1].toMap()["type"].toString(), "solid");
  EXPECT_EQ(m_setup.value("regions/water/patches/inlet/role").toString(), "inlet");
  EXPECT_EQ(m_setup.value("regions/water/patches/shell/role").toString(), "wall");
  EXPECT_EQ(m_setup.value("regions/tubes/patches/ends/role").toString(), "wall");
  EXPECT_EQ(m_setup.value("regions/water/patches/water_to_tubes/role").toString(), "interface");
  EXPECT_EQ(m_setup.value("regions/water/material").toString(), "Air");
  EXPECT_EQ(m_setup.value("regions/tubes/material").toString(), "Aluminium");

  // The panels follow the region chosen
  EXPECT_EQ(m_setup.currentRegion(), "water");
  m_setup.setCurrentRegion("tubes");
  EXPECT_EQ(m_setup.regionView().value("name").toString(), "tubes");
  EXPECT_EQ(m_setup.regionView().value("type").toString(), "solid");
  EXPECT_NEAR(m_setup.regionView().value("thermalDiffusivity").toDouble(), 200.0 / (2700 * 900), 1e-12);
  // Heat sources are offered in either, and each region lists its own
  const auto sources = [&] { return m_setup.regionView().value("addons").toMap().value("heatSource").toMap(); };
  EXPECT_TRUE(sources().value("available").toBool()) << sources().value("reason").toString().toStdString();
  EXPECT_EQ(sources().value("collection").toString(), "regions/tubes/addons.heatSource");
  ASSERT_TRUE(m_setup.addItem("regions/tubes/addons.heatSource", "heater"));
  EXPECT_EQ(sources().value("instances").toList().size(), 1);
  m_setup.setCurrentRegion("water");
  EXPECT_TRUE(sources().value("available").toBool());
  EXPECT_TRUE(sources().value("instances").toList().isEmpty());
  // The interface couples T, and nothing in the case is an error
  QStringList errors;
  for (const QVariant &issue : m_setup.issues()) {
    if (issue.toMap().value("severity") == "error")
      errors << issue.toMap().value("message").toString();
  }
  EXPECT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
}

// Volume of fluid: Run offers the interface's Courant number and the largest step, which
// reach controlDict; Numerics' Interface shows the fraction solver's MULES controls, apart
// from its linear solver's, and an override of one reaches fvSolution
TEST_F(PhysicsSetupTest, VolumeOfFluidOffersTheInterfacesCourantNumberAndMulesControls) {
  ASSERT_TRUE(m_setup.setSolver("interFoam"));
  m_setup.syncPatches({"walls", "atmosphere"}, {{"walls", "wall"}, {"atmosphere", "patch"}});
  ASSERT_TRUE(m_setup.addItem("regions/fluid/phases", "water"));
  ASSERT_TRUE(m_setup.addItem("regions/fluid/phases", "air"));
  QStringList keys;
  for (const QVariant &control : m_setup.runControls())
    keys << control.toMap().value("key").toString();
  EXPECT_EQ(keys, (QStringList{"endTime", "deltaT", "writeInterval", "maxCo", "maxAlphaCo", "maxDeltaT"}));
  const QVariantMap view = m_setup.numerics();
  QStringList interfaceKeys;
  for (const QVariant &control : view.value("interfaceControls").toList())
    interfaceKeys << control.toMap().value("key").toString();
  // cAlpha where the fork's interFoam reads it (vof:cAlpha)
  interfaceKeys.removeAll("cAlpha");
  EXPECT_EQ(interfaceKeys, (QStringList{"nAlphaCorr", "nAlphaSubCycles", "MULESCorr", "nLimiterIter"})) << interfaceKeys.join(' ').toStdString();
  const QVariantMap correctors = find(view.value("interfaceControls").toList(), "key", "nAlphaCorr");
  EXPECT_EQ(correctors.value("value").toInt(), 2);
  // Not repeated in the fraction's linear solver
  for (const QVariant &solver : view.value("solvers").toList()) {
    if (!solver.toMap().value("key").toString().startsWith("\"alpha"))
      continue;
    for (const QVariant &entry : solver.toMap().value("entries").toList())
      EXPECT_NE(entry.toMap().value("key").toString(), QStringLiteral("nAlphaCorr"));
  }
  ASSERT_TRUE(m_setup.setValueJson(correctors.value("path").toString(), "3"));
  EXPECT_EQ(find(m_setup.numerics().value("interfaceControls").toList(), "key", "nAlphaCorr").value("value").toInt(), 3);

  // simpleFoam has neither
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  EXPECT_TRUE(m_setup.numerics().value("interfaceControls").toList().isEmpty());
  EXPECT_TRUE(find(m_setup.runControls(), "key", "maxAlphaCo").isEmpty());
}

// A fluid's viscosity model decides which of its material's properties show: a power law's
// consistency and index, not ν, and none of them for a Newtonian fluid or a solver with no
// model to choose. A VoF phase has a model of its own (ESI), shown with its material's
// properties; the database's materials say what they are and where their values come from
TEST_F(PhysicsSetupTest, AViscosityModelShowsTheMaterialPropertiesItReads) {
  const auto keys = [](const QVariantList &properties) {
    QStringList list;
    for (const QVariant &property : properties)
      list << property.toMap().value("key").toString();
    return list;
  };
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/material", "LDPE"));
  const auto shown = [&] { return keys(m_setup.regionView().value("material").toMap().value("properties").toList()); };
  EXPECT_TRUE(shown().contains("nu"));
  EXPECT_FALSE(shown().contains("K"));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/modules/rheology/model", "powerLaw"));
  EXPECT_TRUE(shown().contains("K"));
  EXPECT_TRUE(shown().contains("etaMax"));
  EXPECT_FALSE(shown().contains("nu"));
  EXPECT_FALSE(shown().contains("lambda"));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/modules/rheology/model", "BirdCarreau"));
  EXPECT_TRUE(shown().contains("lambda"));
  EXPECT_FALSE(shown().contains("K"));
  ASSERT_TRUE(m_setup.setSolver("icoFoam"));
  EXPECT_TRUE(shown().contains("nu"));
  EXPECT_FALSE(shown().contains("eta0"));

  ASSERT_TRUE(m_setup.setSolver("multiphaseInterFoam"));
  const QString phases = "regions/fluid/phases";
  ASSERT_TRUE(m_setup.addItem(phases, "skin"));
  ASSERT_TRUE(m_setup.addItem(phases, "core"));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/phases/skin/material", "LDPE"));
  const auto item = [this](int i) {
    return m_setup.regionView().value("collections").toList().first().toMap().value("items").toList()[i].toMap();
  };
  const QVariantMap viscosity = find(item(0).value("options").toList(), "key", "viscosity");
  ASSERT_FALSE(viscosity.isEmpty());
  EXPECT_EQ(viscosity.value("value").toString(), "Newtonian");
  EXPECT_EQ(viscosity.value("path").toString(), "regions/fluid/phases/skin/viscosity");
  EXPECT_TRUE(keys(item(0).value("properties").toList()).contains("nu"));
  ASSERT_TRUE(m_setup.setValue("regions/fluid/phases/skin/viscosity", "powerLaw"));
  EXPECT_EQ(keys(item(0).value("properties").toList()), (QStringList{"rho", "K", "n", "etaMin", "etaMax"}));
  EXPECT_DOUBLE_EQ(find(item(0).value("properties").toList(), "key", "n").value("value").toDouble(), 0.4);
  EXPECT_FALSE(item(0).value("userMaterial").toBool());
  // Editing one makes the phase's material the user's
  ASSERT_TRUE(m_setup.setMaterialProperty("regions/fluid/phases/skin", "n", 0.35));
  EXPECT_EQ(item(0).value("material").toString(), "LDPE (custom)");
  EXPECT_TRUE(item(0).value("userMaterial").toBool());
  EXPECT_DOUBLE_EQ(find(item(0).value("properties").toList(), "key", "n").value("value").toDouble(), 0.35);

  const QVariantMap ldpe = find(m_setup.materials("incompressibleFluid"), "name", "LDPE");
  EXPECT_EQ(ldpe.value("category").toString(), "polymerMelt");
  EXPECT_DOUBLE_EQ(ldpe.value("T").toDouble(), 463.15);
  EXPECT_FALSE(ldpe.value("source").toString().isEmpty());
}

// The Parameters window: parameters, settings given by them, renames, Cancel, and files
TEST_F(PhysicsSetupTest, ParametersGiveSettingsAndFollowEveryEdit) {
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  m_setup.syncPatches({"inlet", "outlet", "walls"}, {{"inlet", "inlet"}, {"outlet", "outlet"}, {"walls", "wall"}});
  ASSERT_TRUE(m_setup.setParametersJson(R"([{"name": "Uin", "expression": "10", "unit": "m/s"},
                                            {"name": "L", "expression": "0.2", "unit": "m"}])").isEmpty());
  const QString speed = "regions/fluid/patches/inlet/U/speed";
  const QString value = "regions/fluid/patches/inlet/U/value";
  // A setting at its default, given by an expression; a number alone is a number
  EXPECT_TRUE(m_setup.setValueExpression(speed, "", "2*Uin", "10").isEmpty());
  EXPECT_EQ(m_setup.value(speed).toDouble(), 20);
  EXPECT_EQ(m_setup.expressionsAt(speed).value("").toMap().value("expression").toString(), "2*Uin");
  EXPECT_FALSE(m_setup.setValueExpression(speed, "", "2*nothing").isEmpty());
  EXPECT_FALSE(m_setup.setValueExpression(speed, "", "2*").isEmpty());
  EXPECT_TRUE(m_setup.setValueExpression(value, "1", "Uin/10", "[10, 0, 0]").isEmpty());
  // (dormant under the inlet's default condition, so read from the store)
  const auto stored = [this](const QString &path) { return m_project.caseModel().setup.values.value(path); };
  EXPECT_EQ(stored(value), QJsonValue(QJsonArray{10, 1, 0}));

  // Units: a length given to a speed is warned of, not refused
  EXPECT_TRUE(m_setup.setValueExpression(speed, "", "L").isEmpty());
  const auto warned = [this](const QString &path) {
    for (const QVariant &issue : m_setup.issues()) {
      const QVariantMap map = issue.toMap();
      if (map.value("target").toString() == path && map.value("message").toString().contains("unit"))
        return map.value("severity").toString();
    }
    return QString();
  };
  EXPECT_EQ(warned(speed), "warning");
  EXPECT_TRUE(m_setup.setValueExpression(speed, "", "Uin*3").isEmpty());
  EXPECT_TRUE(warned(speed).isEmpty());
  EXPECT_EQ(m_setup.value(speed).toDouble(), 30);

  // A parameter changed: its settings follow
  m_setup.beginParameterEdit();
  ASSERT_TRUE(m_setup.setParametersJson(R"([{"name": "Uin", "was": "Uin", "expression": "4", "unit": "m/s"},
                                            {"name": "L", "was": "L", "expression": "0.2", "unit": "m"}])").isEmpty());
  EXPECT_EQ(m_setup.value(speed).toDouble(), 12);
  EXPECT_EQ(stored(value).toArray().at(1).toDouble(), 0.4);
  // Two parameters that swap names: their uses follow each
  ASSERT_TRUE(m_setup.setParametersJson(R"([{"name": "L", "was": "Uin", "expression": "4", "unit": "m/s"},
                                            {"name": "Uin", "was": "L", "expression": "0.2", "unit": "m"}])").isEmpty());
  EXPECT_EQ(m_setup.expressionsAt(speed).value("").toMap().value("expression").toString(), "L*3");
  EXPECT_EQ(m_setup.value(speed).toDouble(), 12);
  // Cancel brings back the parameters and expressions, and the numbers
  m_setup.cancelParameterEdit();
  EXPECT_EQ(m_setup.expressionsAt(speed).value("").toMap().value("expression").toString(), "Uin*3");
  EXPECT_EQ(m_setup.value(speed).toDouble(), 30);
  const QVariantList users = m_setup.parameterUsers("Uin");
  ASSERT_EQ(users.size(), 2);
  EXPECT_EQ(users.first().toMap().value("label").toString(), "fluid › inlet › U › speed");
  EXPECT_FALSE(m_setup.setParametersJson(R"([{"name": "endTime", "expression": "1"}])").isEmpty());
  EXPECT_FALSE(m_setup.setParametersJson(R"([{"name": "a", "expression": "1"}, {"name": "a", "expression": "2"}])").isEmpty());

  // Typing a number over a setting drops its expression
  EXPECT_TRUE(m_setup.setValueJson(speed, "7"));
  EXPECT_TRUE(m_setup.expressionsAt(speed).isEmpty());
  // Name a setting's number
  EXPECT_EQ(m_setup.suggestParameterName(speed), "speed_U");
  EXPECT_TRUE(m_setup.makeParameter("Vin", speed, "", "m/s").isEmpty());
  EXPECT_EQ(m_setup.expressionsAt(speed).value("").toMap().value("expression").toString(), "Vin");
  EXPECT_EQ(m_setup.parameterList().last().toMap().value("value").toDouble(), 7);

  // Kept with the project
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  EXPECT_EQ(reopened.caseModel().setup.parameters.size(), 3);
  EXPECT_EQ(reopened.caseModel().setup.values.expression(speed), "Vin");

  // Written and read back as CSV, JSON, and an OpenFOAM dictionary
  for (const char *name : {"p.csv", "p.json", "caseParameters"}) {
    const QUrl file = QUrl::fromLocalFile(m_dir.filePath(name));
    ASSERT_TRUE(m_setup.exportParameters(file).isEmpty()) << name;
    const QVariantMap read = m_setup.readParametersFile(file);
    EXPECT_TRUE(read.value("error").toString().isEmpty()) << name << read.value("error").toString().toStdString();
    const QVariantList rows = read.value("rows").toList();
    ASSERT_EQ(rows.size(), 3) << name;
    EXPECT_EQ(rows.first().toMap().value("name").toString(), "Uin");
    EXPECT_EQ(rows.first().toMap().value("unit").toString(), "m/s") << name;
  }
}
