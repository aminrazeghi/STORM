#include "cfdengine/PhysicsSetup.h"
#include "ProjectManager.h"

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
  ASSERT_TRUE(m_setup.setSolver("icoFoam"));
  EXPECT_EQ(m_setup.regionValues().value("turbulence.model").toString(), QStringLiteral("laminar"));
  EXPECT_EQ(m_setup.solverInfo().value("turbulenceModels").toStringList(), QStringList{"laminar"});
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

  ASSERT_TRUE(m_setup.applyPreset("regions/fluid/patches/inlet", "velocityInlet", {{"velocity", QVariantList{4, 0, 0}}}));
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
