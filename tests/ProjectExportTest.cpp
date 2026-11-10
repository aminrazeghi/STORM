#include "HistoryFixture.h"

#include "cfdengine/history/ProjectExport.h"

#include <QDir>
#include <QProcess>
#include <QRegularExpression>

class ProjectExportTest : public HistoryFixture {
protected:
  QString exportProject(bool includeMesh = false) {
    const QString folder = m_dir.filePath("export");
    QDir(folder).removeRecursively();
    QDir().mkpath(folder);
    EXPECT_TRUE(m_history.exportProject(folder, includeMesh)) << m_errors.join('\n').toStdString();
    return QDir(folder).filePath("box-hpc");
  }
  static QStringList runLines(const QString &script) {
    QStringList lines;
    for (const QString &line : script.split('\n')) {
      if (line.startsWith("run ") || line.startsWith("runParallel ") || line.startsWith("cp ") || line.startsWith("# run"))
        lines << line;
    }
    return lines;
  }
};

TEST_F(ProjectExportTest, AllrunRunsTheMeshCommandsButNotTheGeometryTabs) {
  createProject();
  importStl();
  m_workflow.translateStl("part", 1, 0, 0);
  ASSERT_TRUE(waitForJob());
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();

  const QString root = exportProject();
  const QString allrun = QString::fromUtf8(readFile(root + "/Allrun"));
  EXPECT_EQ(runLines(allrun), (QStringList{"run surfaceCheck constant/triSurface/part.stl", "run blockMesh",
                                           "run surfaceFeatureExtract", "run snappyHexMesh -overwrite", "run checkMesh"}))
      << allrun.toStdString();
  EXPECT_FALSE(allrun.contains("surfaceTransformPoints"));
  EXPECT_TRUE(QFileInfo(root + "/Allrun").isExecutable());

  // The case without its mesh, logs, or Ryujin's own files; the STLs as they are now
  EXPECT_TRUE(QFile::exists(root + "/case/system/snappyHexMeshDict"));
  EXPECT_TRUE(QFile::exists(root + "/case/constant/triSurface/part.stl"));
  EXPECT_FALSE(QFile::exists(root + "/case/constant/polyMesh"));
  EXPECT_FALSE(QFile::exists(root + "/case/meshSteps"));
  EXPECT_FALSE(QFile::exists(root + "/case/logs"));
  EXPECT_FALSE(QFile::exists(root + "/.ryujin"));
  EXPECT_TRUE(readFile(root + "/geometry/part.stl").contains("transformed"));
  EXPECT_TRUE(QFile::exists(root + "/README.txt"));
  // The wordmark heads each, after the shebang and as comments in the scripts
  const QStringList lines = allrun.split('\n');
  EXPECT_EQ(lines[0], QStringLiteral("#!/bin/bash"));
  EXPECT_TRUE(lines[1].startsWith(QString::fromUtf8("#  ██████╗")));
  for (const char *script : {"/Allrun", "/Allclean"}) {
    for (const QString &line : QString::fromUtf8(readFile(root + script)).split('\n')) {
      if (line.contains(QString::fromUtf8("█")))
        EXPECT_TRUE(line.startsWith("# ")) << line.toStdString();
    }
  }
  EXPECT_TRUE(QString::fromUtf8(readFile(root + "/README.txt")).startsWith(QString::fromUtf8(" ██████╗")));

  QProcess bash;
  bash.start("bash", {"-n", root + "/Allrun"});
  ASSERT_TRUE(bash.waitForFinished());
  EXPECT_EQ(bash.exitCode(), 0) << bash.readAllStandardError().toStdString();

  // Not again into the same place
  EXPECT_FALSE(m_history.exportProject(m_dir.filePath("export"), false));
}

TEST_F(ProjectExportTest, AZippedExportUnzipsToTheSameFolderWithAllrunExecutable) {
  createProject();
  importStl();
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  const QString folder = m_dir.filePath("zipped");
  // An earlier export as a folder does not stop a zip, and stays
  QDir().mkpath(folder + "/box-hpc");
  ASSERT_TRUE(m_history.exportProject(folder, false, true)) << m_errors.join('\n').toStdString();
  const QString zip = folder + "/box-hpc.zip";
  ASSERT_TRUE(QFile::exists(zip));
  // Only the zip is added
  EXPECT_EQ(QDir(folder).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden), (QStringList{"box-hpc", "box-hpc.zip"}));

  // Python's zipfile reads it back: each CRC, and the files with their modes
  QProcess python;
  python.start("python3", {"-I", "-c", R"(
import sys, zipfile
z = zipfile.ZipFile(sys.argv[1])
assert z.testzip() is None
z.extractall(sys.argv[2])
for info in z.infolist():
    print(info.filename, oct(info.external_attr >> 16))
)", zip, m_dir.filePath("unzipped")});
  ASSERT_TRUE(python.waitForFinished());
  if (python.error() == QProcess::FailedToStart)
    GTEST_SKIP() << "python3 is not available";
  const QString listing = QString::fromUtf8(python.readAllStandardOutput());
  ASSERT_EQ(python.exitCode(), 0) << python.readAllStandardError().toStdString();
  // Executable by its owner, as written (the rest follows the umask)
  EXPECT_TRUE(listing.contains(QRegularExpression("box-hpc/Allrun 0o1007[0-7][0-7]\\n"))) << listing.toStdString();
  EXPECT_TRUE(listing.contains("box-hpc/case/system/ ")) << listing.toStdString();
  const QString root = m_dir.filePath("unzipped/box-hpc");
  EXPECT_TRUE(QFile::exists(root + "/case/system/snappyHexMeshDict"));
  EXPECT_TRUE(readFile(root + "/Allrun").contains("run snappyHexMesh -overwrite"));
  EXPECT_EQ(readFile(root + "/geometry/part.stl"), readFile(m_dir.filePath("box/geometry/part.stl")));

  // Not over an earlier zip
  EXPECT_FALSE(m_history.exportProject(folder, false, true));
}

TEST_F(ProjectExportTest, OnlyTheLastMeshCountsAndAnUndoneOneNot) {
  createProject();
  importStl();
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(runLines(m_history.exportScript(false)), (QStringList{"run blockMesh", "run checkMesh"}));

  ASSERT_TRUE(m_history.undo());
  EXPECT_TRUE(runLines(m_history.exportScript(false)).contains("run snappyHexMesh -overwrite"));
}

// Including the mesh copies its files; Allrun keeps every meshing command either way
TEST_F(ProjectExportTest, AllrunMeshesWhetherOrNotTheMeshIsIncluded) {
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(runLines(m_history.exportScript(true)), (QStringList{"run blockMesh", "run checkMesh"}));
  EXPECT_EQ(runLines(m_history.exportScript(false)), runLines(m_history.exportScript(true)));
  const QString root = exportProject(true);
  EXPECT_TRUE(QFile::exists(root + "/case/constant/polyMesh/boundary"));
  EXPECT_FALSE(QFile::exists(exportProject(false) + "/case/constant/polyMesh"));
}

TEST_F(ProjectExportTest, AMeshMadeBeforeTheHistoryAsksToBeIncluded) {
  createProject();
  QDir(m_project.caseDirectory()).mkpath("constant/polyMesh");
  writeFile(casePath("constant/polyMesh/boundary"), "old");
  const QVariantMap summary = m_history.exportSummary(false);
  EXPECT_TRUE(summary["hasMesh"].toBool());
  EXPECT_FALSE(summary["meshReproducible"].toBool());
  EXPECT_TRUE(summary["includeMeshSuggested"].toBool());
  EXPECT_FALSE(summary["notes"].toStringList().isEmpty());
}

// Each step read its own snappyHexMeshDict: Allrun puts each back before it, and
// running Allrun with the same programs makes the same mesh
TEST_F(ProjectExportTest, SeparateStepsRunWithTheDictionariesTheyHad) {
  createProject();
  importStl();
  for (const char *step : {"block", "castellated", "snapped"}) {
    m_workflow.runSnappyStep(step);
    ASSERT_TRUE(waitForJob());
  }
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  const QString root = exportProject();
  const QString allrun = QString::fromUtf8(readFile(root + "/Allrun"));
  const QStringList lines = runLines(allrun);
  const int copies = int(std::count_if(lines.begin(), lines.end(), [](const QString &line) { return line.startsWith("cp ../recorded/"); }));
  EXPECT_GE(copies, 2) << allrun.toStdString();
  for (const QString &line : lines) {
    if (line.startsWith("cp ../recorded/"))
      EXPECT_TRUE(QFile::exists(root + "/" + line.section(' ', 1, 1).mid(3))) << line.toStdString();
  }

  QProcess run;
  run.setWorkingDirectory(root);
  run.start("bash", {"-c", QString("source '%1' > /dev/null && ./Allrun").arg(m_install.bashrc())});
  ASSERT_TRUE(run.waitForFinished(20000));
  ASSERT_EQ(run.exitCode(), 0) << run.readAllStandardOutput().toStdString() << run.readAllStandardError().toStdString();
  EXPECT_EQ(readFile(root + "/case/constant/polyMesh/stages"), readFile(casePath("constant/polyMesh/stages")));
  EXPECT_EQ(readFile(root + "/case/constant/polyMesh/stages"), QByteArray("castellatedMesh\nsnap\n"));
  // One log per command, numbered in order
  const QStringList logs = QDir(root + "/case/logs").entryList(QDir::Files, QDir::Name);
  ASSERT_GE(logs.size(), 4);
  EXPECT_EQ(logs[0], QStringLiteral("01-surfaceCheck.log"));
  EXPECT_EQ(logs[1], QStringLiteral("02-blockMesh.log"));
}

TEST_F(ProjectExportTest, EffectiveEntriesFollowEachChain) {
  createProject();
  importStl();
  m_workflow.runSnappyStep("block");
  ASSERT_TRUE(waitForJob());
  m_workflow.runSnappyStep("castellated");
  ASSERT_TRUE(waitForJob());
  m_workflow.extractFeatureEdges();
  ASSERT_TRUE(waitForJob());
  // Castellating again makes the first castellation moot
  m_workflow.runSnappyStep("castellated");
  ASSERT_TRUE(waitForJob());
  QStringList kinds;
  for (const History::Entry *entry : ProjectExport::effectiveEntries(m_history.entries()))
    kinds << entry->operation->kind() + ":" + entry->operation->param("step");
  EXPECT_EQ(kinds, (QStringList{"snappyStep:block", "featureEdges:", "snappyStep:castellated"}));
}

namespace {

QByteArray octahedronStl(double r) {
  const QString v = QString::number(r);
  const QString corners[6] = {v + " 0 0", "-" + v + " 0 0", "0 " + v + " 0", "0 -" + v + " 0", "0 0 " + v, "0 0 -" + v};
  const int faces[8][3] = {{0, 2, 4}, {2, 1, 4}, {1, 3, 4}, {3, 0, 4}, {2, 0, 5}, {1, 2, 5}, {3, 1, 5}, {0, 3, 5}};
  QString text = "solid part\n";
  for (const auto &face : faces) {
    text += " facet normal 0 0 0\n  outer loop\n";
    for (const int corner : face)
      text += "   vertex " + corners[corner] + "\n";
    text += "  endloop\n endfacet\n";
  }
  return (text + "endsolid part\n").toLatin1();
}

// The cells a mesh's owner file notes
long long ownerCells(const QString &caseDirectory) {
  const QString owner = QString::fromLatin1(HistoryFixture::readFile(caseDirectory + "/constant/polyMesh/owner").left(4096));
  const QRegularExpressionMatch match = QRegularExpression("nCells:\\s*(\\d+)").match(owner);
  return match.hasMatch() ? match.captured(1).toLongLong() : -1;
}

} // namespace

// The steps run separately in Ryujin, then Allrun with the real programs elsewhere:
// the same mesh
TEST(ProjectExportInstallTest, AllrunRemakesTheMeshRyujinMade) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_BASHRC is not set";

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  History history(&project, &runner);
  MeshWorkflow workflow(&project, &runner);
  workflow.setHistory(&history);
  project.setHistory(&history);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });
  QObject::connect(&history, &History::errorOccurred, [&](const QString &message) { errors << message; });
  const auto finish = [&] { return pumpUntil([&] { return !workflow.isBusy() && !runner.isRunning(); }, 300000); };

  ASSERT_TRUE(project.newProject(dir.path(), "remade", "simpleFoam"));
  const QString stl = dir.filePath("part.stl");
  HistoryFixture::writeFile(stl, octahedronStl(0.5));
  ASSERT_TRUE(project.importGeometry(stl));
  workflow.setStlBounds({{"part", QVariantList{-0.5, 0.5, -0.5, 0.5, -0.5, 0.5}}});
  workflow.setDomainValue("cells", 0, 12);
  workflow.setDomainValue("cells", 1, 12);
  workflow.setDomainValue("cells", 2, 12);
  for (const char *step : {"block", "castellated", "snapped"}) {
    workflow.runSnappyStep(step);
    ASSERT_TRUE(finish());
    ASSERT_TRUE(errors.isEmpty()) << step << ": " << errors.join('\n').toStdString();
  }
  const long long cells = ownerCells(project.caseDirectory());
  ASSERT_GT(cells, 0);

  const QString folder = dir.filePath("export");
  QDir().mkpath(folder);
  ASSERT_TRUE(history.exportProject(folder, false)) << errors.join('\n').toStdString();
  const QString root = folder + "/remade-hpc";
  QProcess run;
  run.setWorkingDirectory(root);
  run.start("bash", {"-c", QString("source '%1' > /dev/null 2>&1; ./Allrun").arg(bashrc)});
  ASSERT_TRUE(run.waitForFinished(300000));
  ASSERT_EQ(run.exitCode(), 0) << run.readAllStandardOutput().toStdString() << run.readAllStandardError().toStdString();
  EXPECT_EQ(ownerCells(root + "/case"), cells);
}
