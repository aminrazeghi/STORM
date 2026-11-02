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

TEST_F(PhysicsSetupTest, SettingsTheSolverLacksChangeToOnesItHas) {
  m_setup.setRegionValue("turbulence.model", "Smagorinsky");
  ASSERT_TRUE(m_setup.setSolver("simpleFoam"));
  EXPECT_EQ(m_setup.regionValues().value("turbulence.model").toString(), QStringLiteral("kOmegaSST"));
  ASSERT_TRUE(m_setup.setSolver("icoFoam"));
  EXPECT_EQ(m_setup.regionValues().value("turbulence.model").toString(), QStringLiteral("laminar"));
  EXPECT_EQ(m_setup.solverInfo().value("turbulenceModels").toStringList(), QStringList{"laminar"});
  ASSERT_TRUE(m_setup.setSolver("laplacianFoam"));
  EXPECT_EQ(m_project.caseModel().regions.first().type, QStringLiteral("solid"));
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
