#include "FakeFoamInstall.h"
#include "SolverCases.h"
#include "ProjectManager.h"
#include "cfdengine/CaseWriter.h"
#include "cfdengine/DictRenderer.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/PhysicsSetup.h"
#include "cfdengine/SimulationRunner.h"
#include "cfdengine/history/History.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace {

QByteArray readFile(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

// A project with simpleFoam on a (fake) mesh, run with fake programs that behave as the
// real ones do: simpleFoam prints a real v2606 log and writes its last time
class SimulationRunnerTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_dir.isValid());
    m_install.addProgram("simpleFoam", QByteArray("test -f system/controlDict && test -f 0/U || exit 3\n"
                                                  "test -f failnext && { echo '--> FOAM FATAL ERROR: (openfoam-2306)'; "
                                                  "echo 'Bad transport'; echo; exit 1; }\n"
                                                  "echo \"$(grep startFrom system/controlDict)\" > startFrom\n"
                                                  "cat '" STORM_TEST_LOGS_DIR "/esi-simpleFoam.log'\n"
                                                  "test -f slow && sleep 30\n"
                                                  // The residuals function object, as v2606's solverInfo writes
                                                  // them: from the time it started at, one row a step
                                                  "start=$(ls -d [1-9]* 2>/dev/null | sort -n | tail -1)\n"
                                                  "out=postProcessing/residuals/${start:-0}\n"
                                                  "mkdir -p $out\n"
                                                  "printf '# Solver information\\n# Time        \\tp_solver      \\tp_initial     "
                                                  "\\tp_final       \\tp_iters       \\tp_converged   \\n' > $out/solverInfo.dat\n"
                                                  "for t in 1 2 3 4 5; do printf '%s\\tGAMG\\t0.%s\\t0.001\\t3\\tfalse\\n' "
                                                  "$(( ${start:-0} + t )) $t >> $out/solverInfo.dat; done\n"
                                                  "mkdir -p 4 && cp 0/U 4/U\n"));
    // Sets a patch's type in the mesh, as the real one does with -set
    m_install.addProgram("foamDictionary", "test -f \"$1\" || exit 2\necho \"$3 $5\" >> patchTypes\n");
    m_runner.setFoamBashrc(m_install.bashrc());
    ASSERT_TRUE(m_project.newProject(m_dir.path(), "duct", ""));
    ASSERT_TRUE(m_physics.setSolver("simpleFoam"));
    m_physics.syncPatches({"inlet", "outlet", "walls", "frontAndBack"},
                          {{"inlet", "inlet"}, {"outlet", "outlet"}, {"walls", "wall"}, {"frontAndBack", "empty"}});
    QObject::connect(&m_simulation, &SimulationRunner::errorOccurred, [this](const QString &message) { m_errors << message; });
    QObject::connect(&m_simulation, &SimulationRunner::overwriteConfirmationRequired,
                     [this](const QString &file, const QString &) { m_conflicts << file; });
  }

  void addMesh() {
    QDir(m_project.caseDirectory()).mkpath("constant/polyMesh");
    QFile boundary(casePath("constant/polyMesh/boundary"));
    ASSERT_TRUE(boundary.open(QIODevice::WriteOnly));
  }
  QString casePath(const QString &path) const { return m_project.caseDirectory() + "/" + path; }
  bool waitForRun() { return pumpUntil([&] { return !m_simulation.isRunning(); }, 20000); }

  QTemporaryDir m_dir;
  FakeFoamInstall m_install;
  ProjectManager m_project;
  FoamJobRunner m_runner;
  History m_history{&m_project, &m_runner};
  PhysicsSetup m_physics{&m_project};
  SimulationRunner m_simulation{&m_project, &m_runner, &m_history};
  QStringList m_errors;
  QStringList m_conflicts;
};

TEST_F(SimulationRunnerTest, NothingRunsWithoutAMesh) {
  EXPECT_TRUE(m_simulation.blockedReason().contains("mesh"));
  m_simulation.run();
  EXPECT_FALSE(m_simulation.isRunning());
  EXPECT_EQ(m_errors.size(), 1);
}

TEST_F(SimulationRunnerTest, WritingTheCaseReplacesMeshingsPlaceholdersButAsksBeforeAnEdit) {
  // As meshing leaves them
  ASSERT_TRUE(writeCaseFile(m_project.caseDirectory(), "system/controlDict", renderDefaultControlDict("simpleFoam"), nullptr));
  ASSERT_TRUE(writeCaseFile(m_project.caseDirectory(), "system/fvSchemes", renderDefaultFvSchemes(), nullptr));
  // One from before the header had the wordmark is STORM's too
  const QByteArray solution = renderDefaultFvSolution();
  ASSERT_TRUE(writeCaseFile(m_project.caseDirectory(), "system/fvSolution",
                            "/* an older header */\n" + solution.mid(solution.indexOf("FoamFile")), nullptr));
  ASSERT_TRUE(m_simulation.writeCase());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_TRUE(readFile(casePath("system/fvSchemes")).contains("div(phi,U)"));
  for (const char *file : {"0/U", "0/p", "0/k", "0/omega", "0/nut", "constant/transportProperties", "system/fvSolution"})
    EXPECT_TRUE(QFile::exists(casePath(file))) << file;
  EXPECT_FALSE(m_project.caseModel().generatedFiles.value("0/U").isEmpty());
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Write the case"));

  // Written again unchanged, nothing asks; an edit is kept until confirmed
  ASSERT_TRUE(m_simulation.writeCase());
  QFile edited(casePath("system/fvSolution"));
  ASSERT_TRUE(edited.open(QIODevice::Append));
  edited.write("// mine\n");
  edited.close();
  EXPECT_FALSE(m_simulation.writeCase());
  EXPECT_EQ(m_conflicts, QStringList{"system/fvSolution"});
  EXPECT_TRUE(readFile(casePath("system/fvSolution")).contains("// mine"));
  m_simulation.confirmOverwrite();
  EXPECT_FALSE(readFile(casePath("system/fvSolution")).contains("// mine"));

  // Undoing the write brings back what was there
  ASSERT_TRUE(m_history.undo());
  EXPECT_TRUE(readFile(casePath("system/fvSolution")).contains("// mine"));
}

// A source the settings no longer have is deleted from the case, where the solver would
// still read it; one edited outside STORM is asked about first, and undoing brings it back
TEST_F(SimulationRunnerTest, ARemovedHeatSourceLeavesTheCase) {
  ASSERT_TRUE(m_physics.setSolver("buoyantSimpleFoam"));
  m_project.setSetup(cases::buoyantCavity());
  const QString collection = "regions/fluid/addons.heatSource";
  ASSERT_TRUE(m_physics.addItem(collection, "heater"));
  ASSERT_TRUE(m_physics.setValue(collection + "/heater/Q", 50));
  ASSERT_TRUE(m_simulation.writeCase()) << m_errors.join('\n').toStdString();
  const QString sources = casePath("constant/fvOptions");
  EXPECT_TRUE(readFile(sources).contains("(50 0)")) << readFile(sources).toStdString();

  ASSERT_TRUE(m_physics.removeItem(collection, "heater"));
  ASSERT_TRUE(m_simulation.writeCase());
  EXPECT_FALSE(QFile::exists(sources));
  EXPECT_FALSE(m_project.caseModel().generatedFiles.contains("constant/fvOptions"));
  ASSERT_TRUE(m_history.undo());
  EXPECT_TRUE(readFile(sources).contains("(50 0)"));

  // Put back by the undo, it is STORM's again; edited, it is kept until confirmed
  QFile edited(sources);
  ASSERT_TRUE(edited.open(QIODevice::Append));
  edited.write("// mine\n");
  edited.close();
  EXPECT_FALSE(m_simulation.writeCase());
  EXPECT_TRUE(m_conflicts.contains("constant/fvOptions")) << m_conflicts.join(' ').toStdString();
  EXPECT_TRUE(QFile::exists(sources));
  m_simulation.confirmOverwrite();
  EXPECT_FALSE(QFile::exists(sources));
}

// The case's files refer to the parameters, kept in system/caseParameters; edited there
// by hand, they are taken into the project when the case is next written
TEST_F(SimulationRunnerTest, ParametersAreWrittenAsReferencesAndTheirFileEditedByHandIsTakenIn) {
  ASSERT_TRUE(m_physics.setParametersJson(R"([{"name": "Uin", "expression": "10", "unit": "m/s", "comment": "Inlet"},
                                              {"name": "Ufar", "expression": "2*Uin", "unit": "m/s"}])").isEmpty());
  const QString speed = "regions/fluid/patches/inlet/U/speed";
  ASSERT_TRUE(m_physics.setValueExpression(speed, "", "Uin", "10").isEmpty());
  ASSERT_TRUE(m_physics.setValueExpression("regions/fluid/initialFields/U", "0", "-Ufar/4", "[0, 0, 0]").isEmpty());
  ASSERT_TRUE(m_simulation.writeCase());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  const QString u = readFile(casePath("0/U"));
  EXPECT_TRUE(u.contains("#include \"$FOAM_CASE/system/caseParameters\"")) << u.toStdString();
  EXPECT_TRUE(u.contains("refValue        uniform #eval \"-($Uin)\"")) << u.toStdString();
  EXPECT_TRUE(u.contains("internalField   uniform (#eval \"-$Ufar/4\" 0 0)")) << u.toStdString();
  EXPECT_TRUE(readFile(casePath("system/caseParameters")).contains("Ufar            #eval \"2*$Uin\";"));
  // Nothing changed: nothing asks or is read
  ASSERT_TRUE(m_simulation.writeCase());
  EXPECT_TRUE(m_conflicts.isEmpty());

  // Edited by hand: a value changed, a parameter added; the project follows
  QStringList adopted;
  QObject::connect(&m_simulation, &SimulationRunner::parametersAdopted, [&](const QStringList &changes) { adopted = changes; });
  QString text = QString::fromUtf8(readFile(casePath("system/caseParameters")));
  text.replace(QRegularExpression("\\nUin +10;"), "\nUin             3;");
  text.append("H 0.5; // [m] mine\n");
  ASSERT_TRUE(writeCaseFile(m_project.caseDirectory(), "system/caseParameters", text.toUtf8(), nullptr));
  ASSERT_TRUE(m_simulation.writeCase());
  EXPECT_TRUE(m_conflicts.isEmpty()) << m_conflicts.join(' ').toStdString();
  EXPECT_EQ(adopted.size(), 2) << adopted.join('\n').toStdString();
  const CaseSetup &setup = m_project.caseModel().setup;
  EXPECT_EQ(setup.parameter("Uin")->expression, "3");
  EXPECT_EQ(setup.parameter("Uin")->comment, "Inlet");
  ASSERT_NE(setup.parameter("H"), nullptr);
  EXPECT_EQ(setup.values.value(speed).toDouble(), 3);
  EXPECT_EQ(setup.values.value("regions/fluid/initialFields/U").toArray().at(0).toDouble(), -1.5);
  // Written again as STORM writes it, with the new parameter
  EXPECT_TRUE(readFile(casePath("system/caseParameters")).contains("\nH "));

  // A file STORM cannot read is not taken in, and asks before it is replaced
  ASSERT_TRUE(writeCaseFile(m_project.caseDirectory(), "system/caseParameters",
                            readFile(casePath("system/caseParameters")) + "weird { a 1; }\n", nullptr));
  EXPECT_FALSE(m_simulation.writeCase());
  EXPECT_EQ(m_conflicts, QStringList{"system/caseParameters"});
}

TEST_F(SimulationRunnerTest, ARunReportsItsResidualsAndCanBeUndone) {
  addMesh();
  m_simulation.run();
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  ASSERT_TRUE(waitForRun());
  EXPECT_EQ(m_simulation.state(), QStringLiteral("completed")) << m_simulation.message().toStdString();
  EXPECT_EQ(m_simulation.residualFields(), (QStringList{"Ux", "Uy", "p", "epsilon", "k"}));
  EXPECT_EQ(m_simulation.residualSeries("p").size(), 4);
  EXPECT_DOUBLE_EQ(m_simulation.currentTime(), 4);
  EXPECT_TRUE(m_simulation.hasResults());
  // Always from the latest time: a run from the start has deleted the others first
  EXPECT_TRUE(readFile(casePath("startFrom")).contains("latestTime"));
  EXPECT_TRUE(readFile(casePath("system/controlDict")).contains("solverInfo"));
  // Each patch's mesh type, from its role, before the solver
  EXPECT_TRUE(readFile(casePath("patchTypes")).contains("entry0/walls/type wall"));
  EXPECT_TRUE(readFile(casePath("patchTypes")).contains("entry0/frontAndBack/type empty"));
  QString solveState;
  for (const QVariant &step : m_simulation.steps()) {
    if (step.toMap().value("id").toString() == "solve")
      solveState = step.toMap().value("state").toString();
  }
  EXPECT_EQ(solveState, QStringLiteral("done"));

  // Continuing starts from the latest time and keeps the results, and the plot goes on
  // from the residuals the first run wrote up to that time (5 was after it, so it goes)
  m_simulation.run(true);
  ASSERT_TRUE(waitForRun());
  EXPECT_TRUE(readFile(casePath("startFrom")).contains("latestTime"));
  const QVariantList pressure = m_simulation.residualSeries("p");
  ASSERT_EQ(pressure.size(), 8);
  EXPECT_DOUBLE_EQ(pressure.first().toMap().value("x").toDouble(), 1);
  EXPECT_DOUBLE_EQ(pressure.first().toMap().value("y").toDouble(), 0.1);
  EXPECT_DOUBLE_EQ(pressure.at(3).toMap().value("x").toDouble(), 4);
  // Its steps count from the first run's: 4 before it, 4 of its own
  EXPECT_EQ(m_simulation.parser().totalSteps(), 8);

  // Opened again, the project shows both runs' residuals: the first up to 4, then the second's
  ASSERT_TRUE(m_project.openProject(m_project.filePath()));
  const QVariantList reopened = m_simulation.residualSeries("p");
  ASSERT_EQ(reopened.size(), 9);
  EXPECT_DOUBLE_EQ(reopened.last().toMap().value("x").toDouble(), 9);

  // Undoing a run asks, then deletes the solution
  EXPECT_FALSE(m_history.undoWarning().isEmpty());
  ASSERT_TRUE(m_history.undo(true));
  EXPECT_FALSE(m_simulation.hasResults());
  EXPECT_TRUE(QFile::exists(casePath("0/U")));
}

TEST_F(SimulationRunnerTest, AParallelRunDecomposesSolvesWithMpiAndReconstructs) {
  // Each records itself; mpirun runs the program once, as MeshWorkflowTest's does
  m_install.addProgram("decomposePar", "test -f system/decomposeParDict || exit 3\necho \"decomposePar $*\" >> ran\n");
  m_install.addProgram("reconstructPar", "echo reconstructPar >> ran\n");
  m_install.addProgram("mpirun", "echo \"mpirun $3 $(basename $4) $5\" >> ran\nshift 3\nexec \"$@\"\n");
  addMesh();
  // As a project created to solve on 2 processes has it
  ASSERT_TRUE(m_physics.setValue("case/run/processors", 2));
  m_simulation.run();
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  ASSERT_TRUE(waitForRun());
  EXPECT_EQ(m_simulation.state(), QStringLiteral("completed")) << m_simulation.message().toStdString();
  EXPECT_TRUE(readFile(casePath("system/decomposeParDict")).contains("numberOfSubdomains 2;"));
  EXPECT_EQ(QString::fromUtf8(readFile(casePath("ran"))).split('\n', Qt::SkipEmptyParts),
            (QStringList{"decomposePar -force", "mpirun 2 simpleFoam -parallel", "reconstructPar"}));

  // Continuing solves and reconstructs again, without decomposing
  QFile::remove(casePath("ran"));
  m_simulation.run(true);
  ASSERT_TRUE(waitForRun());
  EXPECT_EQ(QString::fromUtf8(readFile(casePath("ran"))).split('\n', Qt::SkipEmptyParts),
            (QStringList{"mpirun 2 simpleFoam -parallel", "reconstructPar"}));
}

TEST_F(SimulationRunnerTest, AFailedRunSaysWhyAndAStoppedOneCanContinue) {
  addMesh();
  ASSERT_TRUE(QFile(casePath("failnext")).open(QIODevice::WriteOnly));
  m_simulation.run();
  ASSERT_TRUE(waitForRun());
  EXPECT_EQ(m_simulation.state(), QStringLiteral("failed"));
  EXPECT_TRUE(m_simulation.message().contains("Bad transport")) << m_simulation.message().toStdString();
  QFile::remove(casePath("failnext"));

  m_errors.clear();
  ASSERT_TRUE(QFile(casePath("slow")).open(QIODevice::WriteOnly));
  m_simulation.run();
  ASSERT_TRUE(m_simulation.isRunning());
  ASSERT_TRUE(pumpUntil([&] { return m_runner.isRunning(); }));
  m_simulation.stop();
  ASSERT_TRUE(waitForRun());
  EXPECT_EQ(m_simulation.state(), QStringLiteral("stopped"));
  EXPECT_TRUE(m_errors.isEmpty());
}

namespace {

// pitzDaily meshed with the tutorial's blockMeshDict, set up and run through
// SimulationRunner with a real installation
void runPitzDaily(const QString &bashrc, const QString &tutorial, int processors = 1) {
  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  History history(&project, &runner);
  PhysicsSetup physics(&project);
  SimulationRunner simulation(&project, &runner, &history);
  QStringList errors;
  QObject::connect(&simulation, &SimulationRunner::errorOccurred, [&](const QString &message) { errors << message; });
  const auto finish = [&] { return pumpUntil([&] { return !simulation.isRunning() && !runner.isRunning(); }, 300000); };

  ASSERT_TRUE(project.newProject(dir.path(), "pitz", "", 1, processors));
  const FoamEnvironment *environment = runner.environment();
  ASSERT_TRUE(environment);
  const QString caseDirectory = project.caseDirectory();
  ASSERT_TRUE(QFile::copy(QDir(environment->root()).filePath("tutorials/" + tutorial + "/system/blockMeshDict"),
                          caseDirectory + "/system/blockMeshDict"));
  writeCaseFile(caseDirectory, "system/controlDict", renderDefaultControlDict("simpleFoam"), nullptr);
  writeCaseFile(caseDirectory, "system/fvSchemes", renderDefaultFvSchemes(), nullptr);
  writeCaseFile(caseDirectory, "system/fvSolution", renderDefaultFvSolution(), nullptr);
  ASSERT_TRUE(runner.run("blockMesh", {}, caseDirectory));
  ASSERT_TRUE(finish());

  ASSERT_TRUE(physics.setSolver("simpleFoam"));
  physics.syncPatches({"inlet", "outlet", "upperWall", "lowerWall", "frontAndBack"},
                      {{"inlet", "inlet"}, {"outlet", "outlet"}, {"upperWall", "wall"}, {"lowerWall", "wall"}, {"frontAndBack", "empty"}});
  physics.setValue("case/time/endTime", 10);
  physics.setValue("case/time/writeInterval", 5);
  ASSERT_TRUE(physics.addItem("regions/fluid/addons.probes", "probe1"));
  physics.setValue("regions/fluid/addons.probes/probe1/points", QVariantList{QVariantList{0.1, 0, 0}});
  ASSERT_TRUE(physics.addItem("regions/fluid/addons.pressurePa", "pressurePa"));

  simulation.run();
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(simulation.state() == "completed" || simulation.state() == "converged") << simulation.message().toStdString();
  EXPECT_EQ(simulation.residualSeries("p").size(), 10);
  EXPECT_TRUE(QFile::exists(caseDirectory + "/10/static(p)"));
  EXPECT_TRUE(QDir(caseDirectory + "/postProcessing/probe1").exists());
  // In parallel, solved on each process and reconstructed
  if (processors > 1) {
    EXPECT_TRUE(QFile::exists(caseDirectory + QStringLiteral("/processor%1/10/U").arg(processors - 1)));
    EXPECT_TRUE(QFile::exists(caseDirectory + "/10/U"));
  }

  // Pa again for the saved times, without solving
  QFile::remove(caseDirectory + "/5/static(p)");
  simulation.postProcess();
  ASSERT_TRUE(finish());
  EXPECT_EQ(simulation.state(), QStringLiteral("completed")) << simulation.message().toStdString();
  EXPECT_TRUE(QFile::exists(caseDirectory + "/5/static(p)"));
}

} // namespace

TEST(SimulationRunnerInstallTest, PitzDailyRunsFromTheProjectOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runPitzDaily(bashrc, "incompressible/simpleFoam/pitzDaily");
}

TEST(SimulationRunnerInstallTest, PitzDailyRunsFromTheProjectOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runPitzDaily(bashrc, "incompressibleFluid/pitzDailySteady");
}

TEST(SimulationRunnerInstallTest, PitzDailyRunsInParallelOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runPitzDaily(bashrc, "incompressible/simpleFoam/pitzDaily", 2);
}

TEST(SimulationRunnerInstallTest, PitzDailyRunsInParallelOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runPitzDaily(bashrc, "incompressibleFluid/pitzDailySteady", 2);
}

// With auto sync on, as the app has it, a change to a condition reaches 0/ shortly after
TEST_F(SimulationRunnerTest, TheCaseFollowsTheSettings) {
  m_simulation.setAutoSync(true);
  ASSERT_TRUE(pumpUntil([&] { return QFile::exists(casePath("0/U")); }));
  ASSERT_TRUE(m_physics.setValueJson("regions/fluid/patches/inlet/U/type", "\"surfaceNormalFixedValue\""));
  ASSERT_TRUE(m_physics.setValueJson("regions/fluid/patches/inlet/U/speed", "4"));
  ASSERT_TRUE(pumpUntil([&] { return readFile(casePath("0/U")).contains("refValue        uniform -4;"); }))
      << readFile(casePath("0/U")).toStdString();
  EXPECT_TRUE(m_simulation.caseStatus().isEmpty());
  // Following the settings is not an undo operation
  EXPECT_NE(m_history.undoLabel(), QStringLiteral("Write the case"));

  // An edit outside STORM stops it, and says so
  QFile edited(casePath("0/U"));
  ASSERT_TRUE(edited.open(QIODevice::Append));
  edited.write("// mine\n");
  edited.close();
  ASSERT_TRUE(m_physics.setValueJson("regions/fluid/patches/inlet/U/speed", "5"));
  ASSERT_TRUE(pumpUntil([&] { return !m_simulation.caseStatus().isEmpty(); }));
  EXPECT_TRUE(m_simulation.caseStatus().contains("0/U"));
  EXPECT_TRUE(readFile(casePath("0/U")).contains("// mine"));
  EXPECT_TRUE(m_conflicts.isEmpty());
}

// A save while meshing runs (a new example's mesh saves the project) writes the case
// once that job ends, not never
TEST_F(SimulationRunnerTest, TheCaseFollowsTheSettingsOnceAnotherJobEnds) {
  m_install.addProgram("checkMesh", "sleep 1\n");
  ASSERT_TRUE(m_runner.run("checkMesh", {}, m_project.caseDirectory()));
  m_simulation.setAutoSync(true);
  ASSERT_TRUE(m_project.saveProject());
  ASSERT_TRUE(pumpUntil([&] { return !m_runner.isRunning(); }));
  EXPECT_FALSE(QFile::exists(casePath("0/U")));
  ASSERT_TRUE(pumpUntil([&] { return QFile::exists(casePath("0/U")); }));
  EXPECT_TRUE(m_simulation.caseStatus().isEmpty()) << m_simulation.caseStatus().toStdString();
}

// potentialFoam, like setFields, rewrites the starting fields: they are kept in 0.orig and
// each run copies them to 0 first, so it can run again, and Allrun can on another mesh
TEST_F(SimulationRunnerTest, AStepThatRewrites0StartsFromACopyOf0Orig) {
  // As the real one does, it writes its U over 0/U
  m_install.addProgram("potentialFoam", "test -f 0/U || exit 3\necho '// potentialFoam was here' >> 0/U\n");
  ASSERT_TRUE(m_physics.setValue("case/run/initializeFlow", true));
  addMesh();
  ASSERT_TRUE(m_simulation.writeCase());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  // The fields as written in 0.orig, and 0 a copy to run in
  EXPECT_FALSE(readFile(casePath("0.orig/U")).isEmpty());
  EXPECT_EQ(readFile(casePath("0/U")), readFile(casePath("0.orig/U")));
  EXPECT_FALSE(m_project.caseModel().generatedFiles.value("0.orig/U").isEmpty());
  QStringList labels;
  for (const QVariant &step : m_simulation.steps())
    labels << step.toMap().value("id").toString();
  EXPECT_LT(labels.indexOf("restoreInitialFields"), labels.indexOf("potentialFoam")) << labels.join(' ').toStdString();
  EXPECT_GE(labels.indexOf("restoreInitialFields"), 0);

  // Something left in 0 from before goes, as the copy replaces it
  QFile stale(casePath("0/stale"));
  ASSERT_TRUE(stale.open(QIODevice::WriteOnly));
  stale.close();
  m_simulation.run();
  ASSERT_TRUE(waitForRun());
  ASSERT_EQ(m_simulation.state(), QStringLiteral("completed")) << m_simulation.message().toStdString();
  EXPECT_EQ(readFile(casePath("0/U")).count("potentialFoam was here"), 1);
  EXPECT_FALSE(QFile::exists(casePath("0/stale")));
  EXPECT_FALSE(readFile(casePath("0.orig/U")).contains("potentialFoam"));

  // Run again from the start: potentialFoam starts from 0.orig, not from what it wrote
  m_simulation.run();
  ASSERT_TRUE(waitForRun());
  EXPECT_EQ(readFile(casePath("0/U")).count("potentialFoam was here"), 1);

  // Following the settings leaves what potentialFoam wrote, as the fields did not change,
  // and asks about nothing
  m_simulation.setAutoSync(true);
  ASSERT_TRUE(m_physics.setValue("case/time/endTime", 50));
  ASSERT_TRUE(pumpUntil([&] { return readFile(casePath("system/controlDict")).contains("endTime         50;"); }));
  EXPECT_TRUE(readFile(casePath("0/U")).contains("potentialFoam was here"));
  // A field changed in the settings is written to both
  ASSERT_TRUE(m_physics.setValueJson("regions/fluid/patches/inlet/U/speed", "7"));
  ASSERT_TRUE(pumpUntil([&] { return readFile(casePath("0.orig/U")).contains("refValue        uniform -7;"); }))
      << readFile(casePath("0.orig/U")).toStdString();
  ASSERT_TRUE(pumpUntil([&] { return readFile(casePath("0/U")) == readFile(casePath("0.orig/U")); }));
  EXPECT_TRUE(m_simulation.caseStatus().isEmpty()) << m_simulation.caseStatus().toStdString();
  EXPECT_TRUE(m_conflicts.isEmpty());

  // Allrun copies 0.orig to 0 in its place, before potentialFoam
  const QString allrun = m_history.exportScript(false);
  const qsizetype restore = allrun.indexOf("rm -rf 0 && cp -r 0.orig 0");
  ASSERT_GE(restore, 0) << allrun.toStdString();
  EXPECT_LT(restore, allrun.indexOf("run potentialFoam")) << allrun.toStdString();
  EXPECT_FALSE(allrun.contains("run restore0Dir")) << allrun.toStdString();
}

// controlDict starts from the latest time, so a preview of the starting fields with
// results present would have potentialFoam (which has no -time) write over them: refused
TEST_F(SimulationRunnerTest, APreviewWithPotentialFlowLeavesTheResultsAlone) {
  m_install.addProgram("potentialFoam", "echo ran > potentialFoam.ran\n");
  ASSERT_TRUE(m_physics.setValue("case/run/initializeFlow", true));
  addMesh();
  ASSERT_TRUE(m_simulation.writeCase());
  ASSERT_TRUE(QDir(casePath(".")).mkpath("5"));
  QFile result(casePath("5/U"));
  ASSERT_TRUE(result.open(QIODevice::WriteOnly));
  result.write("the run's U\n");
  result.close();
  m_simulation.initialize();
  pumpUntil([&] { return !m_simulation.isRunning(); });
  ASSERT_FALSE(m_errors.isEmpty());
  EXPECT_TRUE(m_errors.last().contains("potentialFoam")) << m_errors.last().toStdString();
  EXPECT_FALSE(QFile::exists(casePath("potentialFoam.ran")));
  EXPECT_EQ(readFile(casePath("5/U")), QStringLiteral("the run's U\n"));
}

// A mesh meshing split into its regions is not split again, and that step counts as done:
// left undone, it made every step after it stale, the solver too, after a run that ended well
TEST_F(SimulationRunnerTest, ARegionMeshAlreadySplitLeavesNoStepStale) {
  m_install.addProgram("chtMultiRegionSimpleFoam", "test -f system/controlDict || exit 3\nmkdir -p 4/fluid 4/solid\n");
  m_install.addProgram("splitMeshRegions", "echo splitMeshRegions >> ran\n");
  ASSERT_TRUE(m_physics.setSolver("chtMultiRegionSimpleFoam"));
  m_project.setSetup(cases::heatedPipe());
  for (const char *region : {"fluid", "solid"}) {
    QDir(m_project.caseDirectory()).mkpath(QStringLiteral("constant/%1/polyMesh").arg(region));
    QFile owner(casePath(QStringLiteral("constant/%1/polyMesh/owner").arg(region)));
    ASSERT_TRUE(owner.open(QIODevice::WriteOnly));
    QFile boundary(casePath(QStringLiteral("constant/%1/polyMesh/boundary").arg(region)));
    ASSERT_TRUE(boundary.open(QIODevice::WriteOnly));
  }
  addMesh();
  m_simulation.run();
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  ASSERT_TRUE(waitForRun());
  EXPECT_EQ(m_simulation.state(), QStringLiteral("completed")) << m_simulation.message().toStdString();
  EXPECT_FALSE(QFile::exists(casePath("ran")));
  for (const QVariant &step : m_simulation.steps()) {
    const QVariantMap map = step.toMap();
    if (map.value("stage").toString() != "mesh")
      EXPECT_EQ(map.value("state").toString(), QStringLiteral("done")) << map.value("id").toString().toStdString();
  }
}
