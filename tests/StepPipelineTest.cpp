#include "SolverCases.h"

#include "cfdengine/solvers/SolverRegistry.h"

#include <gtest/gtest.h>

using namespace cases;

namespace {

// Without the patch types every single-region case sets (PatchTypesFollowTheRoles)
QStringList ids(const StepPipeline &pipeline) {
  QStringList list;
  for (const PipelineStep &step : pipeline.steps()) {
    if (step.stage != QLatin1String("patches"))
      list << step.id;
  }
  return list;
}

QStringList stages(const StepPipeline &pipeline) {
  QStringList list;
  for (const PipelineStep &step : pipeline.steps()) {
    if (step.stage != QLatin1String("patches"))
      list << step.stage;
  }
  return list;
}

} // namespace

TEST(StepPipelineTest, StepsRunInTheOrderOfTheirStages) {
  StepPipeline pipeline;
  // Added out of order
  pipeline.add({"solve", "solve", {"pimpleFoam", {}, {}, false}, {}, {}});
  pipeline.add({"setFields", "init", {"setFields", {}, {}, false}, {}, {}});
  pipeline.add({"blockMesh", "mesh", {"blockMesh", {}, {}, false}, {}, {}});
  pipeline.add({"reconstructPar", "post", {"reconstructPar", {}, {}, false}, {}, {}});
  pipeline.add({"decomposePar", "decompose", {"decomposePar", {}, {}, false}, {}, {}});
  pipeline.add({"split", "regions", {"splitMeshRegions", {}, {}, false}, {}, {}});
  pipeline.add({"topoSet", "zones", {"topoSet", {}, {}, false}, {}, {}});
  pipeline.add({"checkMesh", "mesh", {"checkMesh", {}, {}, false}, {}, {}});
  EXPECT_EQ(ids(pipeline), (QStringList{"blockMesh", "checkMesh", "topoSet", "split", "setFields", "decomposePar", "solve",
                                        "reconstructPar"}));
  EXPECT_EQ(pipeline.commands().first().program, QStringLiteral("topoSet"));
  EXPECT_EQ(pipeline.commands(true).first().program, QStringLiteral("blockMesh"));
}

TEST(StepPipelineTest, SetFieldsRunsOnlyWithInitializationItems) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto inter = registry.createSolver("interFoam", *adapter);
  const StepPipeline withItems = inter->pipeline(inter->interpret(damBreak()), {{"blockMesh", {}, {}, false}});
  // setFields rewrites 0, so the fields are kept in 0.orig and copied to 0 first
  EXPECT_EQ(ids(withItems), (QStringList{"mesh:0:blockMesh", "restoreInitialFields", "setFields", "solve"}));
  EXPECT_EQ(withItems.step("setFields")->inputFiles, (QStringList{"system/setFieldsDict", "0.orig/alpha.water"}));
  EXPECT_EQ(withItems.step("restoreInitialFields")->inputFiles, (QStringList{"0.orig/U", "0.orig/alpha.water", "0.orig/p_rgh"}));
  EXPECT_TRUE(withItems.step("restoreInitialFields")->command.restoresInitialFields());

  CaseSetup none = damBreak();
  none.tree.regions.first().collections.remove("initialization");
  EXPECT_EQ(ids(inter->pipeline(inter->interpret(none))), QStringList{"solve"});

  // A multi-region case is split into its regions first, and decomposed whole
  CaseSetup cht = heatedPipe();
  cht.values.set("case/run/processors", 2);
  const auto multiRegion = registry.createSolver("chtMultiRegionSimpleFoam", *adapter);
  const StepPipeline split = multiRegion->pipeline(multiRegion->interpret(cht));
  // Then each region's patch types in its own mesh: the solid's outer wall a wall
  EXPECT_EQ(stages(split), (QStringList{"regions", "init", "init", "init", "decompose", "solve", "post"}));
  EXPECT_EQ(split.commands().first(), (Command{"splitMeshRegions", {"-cellZones", "-overwrite"}, {}, false}));
  ASSERT_NE(split.step("patchType:solid/outerWall"), nullptr);
  EXPECT_EQ(split.step("patchType:solid/outerWall")->command.arguments.first(), "constant/solid/polyMesh/boundary");
  EXPECT_EQ(split.step("decomposePar")->command.arguments, (QStringList{"-force", "-allRegions"}));
  EXPECT_EQ(split.step("reconstructPar")->command.arguments, QStringList{"-allRegions"});

  // A zone made from a selector is made by topoSet, before anything else
  CaseSetup mrf = pitzDaily("kOmegaSST");
  mrf.tree.regions.first().collections["addons.MRF"] = {"rotor"};
  mrf.values.set("regions/fluid/addons.MRF/rotor/selector",
                 QJsonObject{{"type", "cylinder"}, {"p1", QJsonArray{0, 0, 0}}, {"p2", QJsonArray{0, 0, 1}}, {"radius", 0.1}});
  const auto simple = registry.createSolver("simpleFoam", *adapter);
  const EffectiveCase rotating = simple->interpret(mrf);
  EXPECT_FALSE(hasErrors(rotating.issues));
  EXPECT_EQ(ids(simple->pipeline(rotating)), (QStringList{"topoSet", "solve"}));
  DictBuilder builder;
  ASSERT_FALSE(hasErrors(simple->generate(rotating, builder)));
  EXPECT_EQ(entry(builder, "constant/MRFProperties", {"rotor"}, "cellZone"), QStringLiteral("rotor"));
  EXPECT_TRUE(builder.contains("system/topoSetDict"));
}

TEST(StepPipelineTest, AChangedInputMakesItsStepAndLaterOnesStale) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto inter = registry.createSolver("interFoam", *adapter);
  CaseSetup setup = damBreak();
  const StepPipeline first = inter->pipeline(inter->interpret(setup), {{"blockMesh", {}, {}, false}});
  QMap<QString, QString> recorded;
  EXPECT_EQ(first.states(recorded).value("setFields"), StepState::Pending);
  for (const PipelineStep &step : first.steps())
    first.markDone(step.id, recorded);
  for (const StepState state : first.states(recorded))
    EXPECT_EQ(state, StepState::Done);

  // The water column grows: setFields must run again, and the solver after it
  setup.values.set("regions/fluid/initialization/damFill/selector",
                   QJsonObject{{"type", "box"}, {"min", QJsonArray{0, 0, -1}}, {"max", QJsonArray{0.2, 0.3, 1}}});
  const QMap<QString, StepState> changed = inter->pipeline(inter->interpret(setup), {{"blockMesh", {}, {}, false}}).states(recorded);
  EXPECT_EQ(changed.value("mesh:0:blockMesh"), StepState::Done);
  EXPECT_EQ(changed.value("setFields"), StepState::Stale);
  EXPECT_EQ(changed.value("solve"), StepState::Stale);

  // The end time is the solver's input alone
  CaseSetup longer = damBreak();
  longer.values.set("case/time/endTime", 2);
  const QMap<QString, StepState> later = inter->pipeline(inter->interpret(longer), {{"blockMesh", {}, {}, false}}).states(recorded);
  EXPECT_EQ(later.value("setFields"), StepState::Done);
  EXPECT_EQ(later.value("solve"), StepState::Stale);
}

// Meshing names patches without their roles: before a run each gets the type its role
// needs, with foamDictionary, which both forks have
TEST(StepPipelineTest, PatchTypesFollowTheRoles) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto simple = registry.createSolver("simpleFoam", *adapter);
  const StepPipeline steps = simple->pipeline(simple->interpret(pitzDaily("kEpsilon")), {{"blockMesh", {}, {}, false}});
  QStringList patches;
  for (const PipelineStep &step : steps.steps()) {
    if (step.stage == QLatin1String("patches"))
      patches << step.command.arguments.mid(2).join(' ');
  }
  EXPECT_EQ(patches, (QStringList{"entry0/inlet/type -set patch", "entry0/outlet/type -set patch", "entry0/upperWall/type -set wall",
                                  "entry0/lowerWall/type -set wall", "entry0/frontAndBack/type -set empty"}));
  // After the mesh, before the solver
  EXPECT_EQ(steps.steps().first().stage, QStringLiteral("mesh"));
  EXPECT_EQ(steps.steps()[1].command.program, QStringLiteral("foamDictionary"));
  EXPECT_EQ(steps.steps().last().id, QStringLiteral("solve"));
}
