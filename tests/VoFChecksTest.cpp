#include "SolverCases.h"

#include "cfdengine/CheckMeshReport.h"
#include "cfdengine/VoFChecks.h"
#include "cfdengine/solvers/SolverRegistry.h"

#include <gtest/gtest.h>

#include <cmath>

namespace {

// What checkMesh says of a mesh: its box, its directions, and its smallest cell
CheckMeshReport mesh(const QString &box, const QString &directions, double minVolume) {
  return CheckMeshReport::parse(QStringLiteral("    Overall domain bounding box %1\n    Mesh has 2 geometric (non-empty/wedge) directions %2\n"
                                               "    Min volume = %3. Max volume = 1.  Total volume = 2.  Cell volumes OK.\n")
                                    .arg(box, directions)
                                    .arg(minVolume));
}

QList<Issue> checked(const CaseSetup &setup, const CheckMeshReport &report, const QString &solverId = QStringLiteral("interFoam")) {
  SolverRegistry registry;
  const auto adapter = cases::esi();
  const auto solver = registry.createSolver(solverId, *adapter);
  return VoFChecks::check(solver->interpret(setup), report);
}

} // namespace

// A 3-D cell's size is its volume's cube root; a 2-D mesh's, across the two directions it spans
TEST(VoFChecksTest, TheSmallestCellsSizeIsAcrossTheDirectionsTheMeshSpans) {
  const CheckMeshReport flat = mesh("(0 -0.00625 0) (1 0.00625 2)", "(1 0 1)", 0.0125 * 0.0125 * 0.0125);
  EXPECT_EQ(flat.geometricDirections, QStringLiteral("(1 0 1)"));
  EXPECT_NEAR(flat.smallestCellSize(), 0.0125, 1e-7);
  // 2-D, one cell 10 mm deep, 5 mm across
  EXPECT_NEAR(mesh("(0 0 0) (1 0.01 1)", "(1 0 1)", 0.005 * 0.005 * 0.01).smallestCellSize(), 0.005, 1e-7);
  EXPECT_NEAR(mesh("(0 0 0) (1 1 1)", "(1 1 1)", 8e-9).smallestCellSize(), 0.002, 1e-7);
  EXPECT_EQ(CheckMeshReport().smallestCellSize(), 0);
  // sqrt(rho dx^3 / (2 pi sigma)): Hysing's case 1 on h = 1/80, 2.6 ms
  EXPECT_NEAR(VoFChecks::capillaryTimeStep(550, 24.5, 0.0125), std::sqrt(550 * std::pow(0.0125, 3) / (2 * M_PI * 24.5)), 1e-15);
  EXPECT_NEAR(VoFChecks::capillaryTimeStep(550, 24.5, 0.0125), 0.00264, 1e-5);
}

// The rising bubble with 10 ms steps, which left it 10% slow, is warned of; with 0.5 ms, the
// example's, it is not; the dam break, whose fall through its tank keeps its steps short, is not
TEST(VoFChecksTest, AStepPastTheCapillaryLimitIsWarnedOf) {
  const CheckMeshReport bubbleMesh = mesh("(0 -0.00625 0) (1 0.00625 2)", "(1 0 1)", 0.0125 * 0.0125 * 0.0125);
  CaseSetup bubble = cases::example("risingBubble");
  EXPECT_TRUE(checked(bubble, bubbleMesh).isEmpty());
  bubble.values.set("case/time/maxDeltaT", 0.01);
  const QList<Issue> issues = checked(bubble, bubbleMesh);
  ASSERT_EQ(issues.size(), 1);
  EXPECT_EQ(issues.first().severity, Issue::Severity::Warning);
  EXPECT_EQ(issues.first().target, QStringLiteral("case/time/maxDeltaT"));
  EXPECT_TRUE(issues.first().message.contains("0.002")) << issues.first().message.toStdString();

  // damBreak's mesh: 0.584 m square, 14.6 mm deep, cells about 12.7 mm
  const CheckMeshReport damMesh = mesh("(0 0 0) (0.584 0.584 0.0146)", "(1 1 0)", 0.0127 * 0.0127 * 0.0146);
  EXPECT_TRUE(checked(cases::example("damBreak"), damMesh).isEmpty());
  // Without a mesh checked, nothing to say
  EXPECT_TRUE(checked(bubble, CheckMeshReport()).isEmpty());
}

// What an opening lets back in is the last phase: water last under an Atmosphere is warned of
TEST(VoFChecksTest, AnOpeningWarnsWhenTheLastPhaseIsNotTheLightest) {
  CaseSetup dam = cases::example("damBreak");
  SolverRegistry registry;
  const auto adapter = cases::esi();
  const auto solver = registry.createSolver("interFoam", *adapter);
  const auto warns = [&](const CaseSetup &setup) {
    for (const Issue &issue : solver->validate(solver->interpret(setup)))
      if (issue.message.contains("put the gas last"))
        return true;
    return false;
  };
  EXPECT_FALSE(warns(dam));
  dam.tree.regions.first().collections["phases"] = {"air", "water"};
  EXPECT_TRUE(warns(dam));
}

// Four phases: the capillary limit of the pair with the tightest, and the last phase lighter
// than every other or warned of
TEST(VoFChecksTest, FourPhasesAreCheckedPairByPairAndPhaseByPhase) {
  const CheckMeshReport damMesh = mesh("(0 0 0) (0.584 0.584 0.0146)", "(1 1 0)", 0.0127 * 0.0127 * 0.0146);
  CaseSetup four = cases::example("damBreak4phase");
  EXPECT_TRUE(checked(four, damMesh, "multiphaseInterFoam").isEmpty());
  // Mercury and oil's tension made strong: theirs is the tightest limit, about 2 ms
  four.values.set("regions/fluid/pairs/phases/mercury+oil/sigma", 500);
  const QList<Issue> issues = checked(four, damMesh, "multiphaseInterFoam");
  ASSERT_EQ(issues.size(), 1);
  EXPECT_TRUE(issues.first().message.contains("mercury and oil")) << issues.first().message.toStdString();

  SolverRegistry registry;
  const auto adapter = cases::esi();
  const auto solver = registry.createSolver("multiphaseInterFoam", *adapter);
  const auto warning = [&](const CaseSetup &setup) {
    for (const Issue &issue : solver->validate(solver->interpret(setup)))
      if (issue.message.contains("put the gas last"))
        return issue.message;
    return QString();
  };
  CaseSetup dam = cases::example("damBreak4phase");
  EXPECT_TRUE(warning(dam).isEmpty());
  dam.tree.regions.first().collections["phases"] = {"water", "oil", "air", "mercury"};
  const QString message = warning(dam);
  EXPECT_TRUE(message.contains("mercury") && message.contains("air")) << message.toStdString();
}
