#include "FakeFoamInstall.h"
#include "ProjectManager.h"
#include "cfdengine/CaseWriter.h"
#include "cfdengine/CheckMeshReport.h"
#include "cfdengine/DictRenderer.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/MeshWorkflow.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>

#include <cmath>

#include <gtest/gtest.h>

namespace {

QVariantList boundsList(double x0, double x1, double y0, double y1, double z0, double z1) {
  return {x0, x1, y0, y1, z0, z1};
}

QByteArray readFile(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void writeFile(const QString &path, const QByteArray &contents) {
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write(contents);
}

// checkMesh v2606, real output, cut to the lines around what is parsed
const char *const kCheckMeshOk = R"(Create mesh for time = 0

Check mesh...

Mesh stats
    points:           125
    faces:            240
    internal faces:   144
    cells:            64
    faces per cell:   6
    boundary patches: 6

Checking geometry...
    Overall domain bounding box (0 0 0) (1 1 1)
    Max aspect ratio = 1.5 OK.
    Mesh non-orthogonality Max: 12.5 average: 3.25
    Non-orthogonality check OK.
    Max skewness = 0.25 OK.

Mesh OK.

End
)";

} // namespace

class MeshWorkflowTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_dir.isValid());
    m_install.addProgram("blockMesh", "test -f system/blockMeshDict && test -f system/controlDict || exit 3\n"
                                      "mkdir -p constant/polyMesh && touch constant/polyMesh/boundary\n");
    m_install.addProgram("checkMesh", QByteArray("cat <<'EOF'\n") + kCheckMeshOk + "EOF\n");
    m_runner.setFoamBashrc(m_install.bashrc());
    QObject::connect(&m_workflow, &MeshWorkflow::errorOccurred,
                     [this](const QString &message) { m_errors << message; });
    QObject::connect(&m_workflow, &MeshWorkflow::overwriteConfirmationRequired,
                     [this](const QString &, const QString &change) { m_conflicts << change; });
    QObject::connect(&m_workflow, &MeshWorkflow::meshReady,
                     [this](const QString &caseDir) { m_meshReady << caseDir; });
  }

  void createProject() {
    ASSERT_TRUE(m_project.newProject(m_dir.path(), "box", "simpleFoam"));
  }

  void importStl(const QString &name = "part", const QVariantList &bounds = boundsList(0, 2, 0, 1, 0, 0.5)) {
    m_workflow.setStlBounds({{name, bounds}});
  }

  QString dictPath() const { return m_project.caseDirectory() + "/system/blockMeshDict"; }

  bool waitForJob() {
    return pumpUntil([&] { return !m_workflow.isBusy(); });
  }

  QTemporaryDir m_dir;
  FakeFoamInstall m_install;
  ProjectManager m_project;
  FoamJobRunner m_runner;
  MeshWorkflow m_workflow{&m_project, &m_runner};
  QStringList m_errors;
  QStringList m_conflicts;
  QStringList m_meshReady;
};

TEST_F(MeshWorkflowTest, NoStlBlocksGeneration) {
  createProject();
  EXPECT_FALSE(m_workflow.blockedReason().isEmpty());

  m_workflow.generateMesh();

  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_FALSE(QFile::exists(dictPath()));
}

TEST_F(MeshWorkflowTest, ImportAutosizesDomainTenPercentBeyondStlOnEachSide) {
  createProject();
  importStl();

  const BlockMeshSettings &domain = m_project.caseModel().blockMesh;
  EXPECT_TRUE(domain.hasDomain);
  EXPECT_DOUBLE_EQ(domain.min[0], -0.2);
  EXPECT_DOUBLE_EQ(domain.max[0], 2.2);
  EXPECT_DOUBLE_EQ(domain.min[1], -0.1);
  EXPECT_DOUBLE_EQ(domain.max[1], 1.1);
  EXPECT_DOUBLE_EQ(domain.min[2], -0.05);
  EXPECT_DOUBLE_EQ(domain.max[2], 0.55);
  // Roughly cubic cells, 20 along the longest side
  EXPECT_EQ(domain.cells, (std::array<int, 3>{20, 10, 5}));
  EXPECT_TRUE(m_workflow.blockedReason().isEmpty());
}

TEST_F(MeshWorkflowTest, AutosizeUsesTheChosenMarginWhichIsSavedWithTheProject) {
  createProject();
  importStl();

  m_workflow.setAutosizePercent(5);
  EXPECT_DOUBLE_EQ(m_project.caseModel().blockMesh.max[0], 2.2); // only on Autosize

  m_workflow.autosize();
  EXPECT_DOUBLE_EQ(m_project.caseModel().blockMesh.min[0], -0.1);
  EXPECT_DOUBLE_EQ(m_project.caseModel().blockMesh.max[0], 2.1);

  ASSERT_TRUE(m_project.saveProject());
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  EXPECT_EQ(reopened.caseModel().blockMesh.autosizePercent, 5);
}

TEST_F(MeshWorkflowTest, DivisionsMustBeWholeNumbers) {
  createProject();
  importStl();
  m_workflow.setDomainValue("cells", 0, 7);

  m_workflow.setDomainValue("cells", 0, 7.5);

  EXPECT_EQ(m_project.caseModel().blockMesh.cells[0], 7);
}

TEST_F(MeshWorkflowTest, StlImportedBeforeProjectSetsDomainWhenProjectIsCreated) {
  importStl();
  EXPECT_FALSE(m_project.caseModel().blockMesh.hasDomain);

  createProject();
  importStl(); // the viewport reloads it from the project

  EXPECT_DOUBLE_EQ(m_project.caseModel().blockMesh.max[0], 2.2);
}

TEST_F(MeshWorkflowTest, NewProjectDoesNotInheritBoundsOfThePreviousProjectsStl) {
  createProject();
  importStl();

  ASSERT_TRUE(m_project.newProject(m_dir.path(), "second", "simpleFoam"));

  EXPECT_FALSE(m_project.caseModel().blockMesh.hasDomain);
  EXPECT_TRUE(m_workflow.stlNames().isEmpty());
  EXPECT_TRUE(m_workflow.preview().isEmpty());
}

TEST_F(MeshWorkflowTest, PreviewFollowsSettingsAndIsEmptyWhenInvalid) {
  createProject();
  EXPECT_TRUE(m_workflow.preview().isEmpty());

  importStl();
  EXPECT_EQ(m_workflow.preview()["x"].toList().size(), 21);
  EXPECT_DOUBLE_EQ(m_workflow.preview()["z"].toList().last().toDouble(), 0.55);

  m_workflow.setDomainValue("cells", 2, 2);
  EXPECT_EQ(m_workflow.preview()["z"].toList().size(), 3);

  m_workflow.setDomainValue("max", 0, -1);
  EXPECT_TRUE(m_workflow.preview().isEmpty());
}

TEST_F(MeshWorkflowTest, EditedValuesSurviveARepeatedBoundsReport) {
  createProject();
  importStl();
  m_workflow.setDomainValue("max", 0, 5);
  m_workflow.setDomainValue("cells", 1, 33);

  importStl(); // the viewport reports again, nothing changed

  EXPECT_EQ(m_project.caseModel().blockMesh.max[0], 5);
  EXPECT_EQ(m_project.caseModel().blockMesh.cells[1], 33);
}

TEST_F(MeshWorkflowTest, ReimportWithNewBoundsAndResetUpdateDomainButKeepCells) {
  createProject();
  importStl();
  m_workflow.setDomainValue("cells", 1, 33);

  importStl("part", boundsList(-1, 1, -1, 1, -1, 1));
  EXPECT_DOUBLE_EQ(m_project.caseModel().blockMesh.min[0], -1.2);
  EXPECT_EQ(m_project.caseModel().blockMesh.cells[1], 33);

  m_workflow.setDomainValue("max", 2, 9);
  m_workflow.autosize();
  EXPECT_DOUBLE_EQ(m_project.caseModel().blockMesh.max[2], 1.2);
}

TEST_F(MeshWorkflowTest, SelectingAnotherStlAppliesItsBounds) {
  createProject();
  m_workflow.setStlBounds({{"a", boundsList(0, 1, 0, 1, 0, 1)}, {"b", boundsList(0, 7, 0, 7, 0, 7)}});
  EXPECT_EQ(m_workflow.selectedStl(), QStringLiteral("a"));

  m_workflow.selectStl("b");

  EXPECT_DOUBLE_EQ(m_project.caseModel().blockMesh.max[0], 7.7);
}

TEST_F(MeshWorkflowTest, RemovingTheLastStlBlocksGenerationButKeepsDomain) {
  createProject();
  importStl();

  m_workflow.setStlBounds({});

  EXPECT_FALSE(m_workflow.blockedReason().isEmpty());
  EXPECT_TRUE(m_project.caseModel().blockMesh.hasDomain);
}

TEST_F(MeshWorkflowTest, FlatStlIsReportedAsInvalidDomain) {
  createProject();
  importStl("sheet", boundsList(0, 1, 0, 1, 0, 0));

  EXPECT_TRUE(m_workflow.domainError().contains("zMax"));
  m_workflow.generateMesh();
  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_FALSE(QFile::exists(dictPath()));
}

TEST_F(MeshWorkflowTest, GenerateWritesCaseRunsBlockMeshAndSavesProject) {
  createProject();
  importStl();

  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());

  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(m_meshReady, QStringList{m_project.caseDirectory()});
  EXPECT_TRUE(m_workflow.hasMesh());
  EXPECT_FALSE(m_project.isModified());

  const QJsonObject json = QJsonDocument::fromJson(readFile(m_project.filePath())).object();
  EXPECT_DOUBLE_EQ(json["blockMesh"].toObject()["max"].toArray()[0].toDouble(), 2.2);
  EXPECT_EQ(json["generatedFiles"].toObject()["system/blockMeshDict"].toString(),
            contentHash(readFile(dictPath())));
}

TEST_F(MeshWorkflowTest, ReopeningKeepsSavedDomainOverLoadedStl) {
  createProject();
  importStl();
  m_workflow.setDomainValue("max", 0, 5);
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  const QString path = m_project.filePath();

  m_meshReady.clear();
  ASSERT_TRUE(m_project.openProject(path));

  EXPECT_EQ(m_project.caseModel().blockMesh.max[0], 5);
  EXPECT_EQ(m_meshReady.size(), 1);
  importStl(); // the viewport reloads it from the project
  EXPECT_EQ(m_project.caseModel().blockMesh.max[0], 5);

  // No false alarm: the dictionary on disk is the one Ryujin wrote
  m_workflow.setDomainValue("cells", 0, 7);
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(m_conflicts.isEmpty());
  EXPECT_TRUE(readFile(dictPath()).contains("(7 "));
}

TEST_F(MeshWorkflowTest, ImportingStlAfterReopeningKeepsSavedDomainUntilReset) {
  createProject();
  importStl();
  m_workflow.setDomainValue("max", 0, 5);
  ASSERT_TRUE(m_project.saveProject());
  const QString path = m_project.filePath();

  // A new session: nothing is imported yet
  ProjectManager project;
  FoamJobRunner runner;
  MeshWorkflow workflow(&project, &runner);
  ASSERT_TRUE(project.openProject(path));
  workflow.setStlBounds({{"part", boundsList(0, 2, 0, 1, 0, 0.5)}});
  EXPECT_EQ(project.caseModel().blockMesh.max[0], 5);
  EXPECT_TRUE(workflow.blockedReason().isEmpty());

  workflow.autosize();
  EXPECT_DOUBLE_EQ(project.caseModel().blockMesh.max[0], 2.2);
}

TEST_F(MeshWorkflowTest, ManualEditIsKeptUntilOverwriteIsConfirmed) {
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  m_meshReady.clear();

  const QByteArray edited = readFile(dictPath()) + "// my edit\n";
  writeFile(dictPath(), edited);
  m_workflow.setDomainValue("cells", 0, 7);

  m_workflow.generateMesh();
  ASSERT_EQ(m_conflicts.size(), 1);
  EXPECT_TRUE(m_conflicts[0].contains("- // my edit"));
  EXPECT_EQ(readFile(dictPath()), edited);
  EXPECT_FALSE(m_workflow.isBusy());
  EXPECT_TRUE(m_meshReady.isEmpty());

  m_workflow.generateMesh(true);
  ASSERT_TRUE(waitForJob());
  EXPECT_FALSE(readFile(dictPath()).contains("my edit"));
  EXPECT_EQ(m_meshReady.size(), 1);
}

TEST_F(MeshWorkflowTest, DictionaryNotWrittenByRyujinCountsAsEdited) {
  createProject();
  importStl();
  writeFile(dictPath(), "hand written\n");

  m_workflow.generateMesh();

  EXPECT_EQ(m_conflicts.size(), 1);
  EXPECT_EQ(readFile(dictPath()), QByteArray("hand written\n"));
}

TEST_F(MeshWorkflowTest, MeshingLeavesExistingSolverFilesAlone) {
  createProject();
  importStl();
  const QString controlDict = m_project.caseDirectory() + "/system/controlDict";
  writeFile(controlDict, "mine\n");

  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());

  EXPECT_EQ(readFile(controlDict), QByteArray("mine\n"));
  EXPECT_TRUE(QFile::exists(m_project.caseDirectory() + "/system/fvSchemes"));
  EXPECT_TRUE(m_conflicts.isEmpty());
}

TEST_F(MeshWorkflowTest, BlockMeshFailureIsReportedAndNoMeshIsLoaded) {
  m_install.addProgram("blockMesh", "echo broken; exit 4\n");
  createProject();
  importStl();

  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());

  ASSERT_EQ(m_errors.size(), 1);
  EXPECT_TRUE(m_errors[0].contains("exit code 4"));
  EXPECT_TRUE(m_meshReady.isEmpty());
  EXPECT_FALSE(m_workflow.hasMesh());
}

TEST_F(MeshWorkflowTest, CheckMeshProducesReport) {
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());

  m_workflow.checkMesh();
  ASSERT_TRUE(m_workflow.isBusy());
  ASSERT_TRUE(waitForJob());

  EXPECT_TRUE(m_errors.isEmpty());
  EXPECT_TRUE(m_workflow.checkReport()["ok"].toBool());
  EXPECT_EQ(m_workflow.checkReport()["cells"].toLongLong(), 64);
}

TEST_F(MeshWorkflowTest, ForeignJobCompletionIsNotMistakenForMeshing) {
  m_install.addProgram("other", "exit 0\n");
  createProject();
  importStl();

  ASSERT_TRUE(m_runner.run("other", {}, m_project.caseDirectory()));
  m_workflow.generateMesh();
  EXPECT_EQ(m_errors.size(), 1);
  ASSERT_TRUE(pumpUntil([&] { return !m_runner.isRunning(); }));
  EXPECT_TRUE(m_meshReady.isEmpty());
}

TEST(BlockMeshSettingsTest, RendersEveryValueAndRoundTripsJson) {
  BlockMeshSettings settings;
  settings.autosizePercent = 0;
  settings.fitToBounds({-0.5, 1.25, 0, 1, 2e-5, 3});
  settings.cells = {4, 5, 6};
  settings.grading = {1, 2.5, 0.5};

  const QByteArray dict = renderBlockMeshDict(settings);
  EXPECT_TRUE(dict.contains("(-0.5 0 2e-05)"));
  EXPECT_TRUE(dict.contains("(1.25 1 3)"));
  EXPECT_TRUE(dict.contains("(4 5 6) simpleGrading (1 2.5 0.5)"));
  EXPECT_TRUE(dict.contains("object      blockMeshDict;"));

  const BlockMeshSettings back = BlockMeshSettings::fromJson(settings.toJson());
  EXPECT_EQ(back.min, settings.min);
  EXPECT_EQ(back.max, settings.max);
  EXPECT_EQ(back.cells, settings.cells);
  EXPECT_EQ(back.grading, settings.grading);
}

TEST(BlockMeshSettingsTest, SegmentPositionsFollowGrading) {
  BlockMeshSettings settings;
  settings.autosizePercent = 0;
  settings.fitToBounds({0, 7, 1, 2, 0, 1});
  settings.cells = {3, 4, 1};
  settings.grading = {4, 1, 9};

  // Sizes 1, 2, 4: the last cell is 4 times the first
  const QVector<double> x = settings.segmentPositions(0);
  ASSERT_EQ(x.size(), 4);
  EXPECT_DOUBLE_EQ(x[1], 1);
  EXPECT_DOUBLE_EQ(x[2], 3);
  EXPECT_EQ(x[3], 7);

  EXPECT_EQ(settings.segmentPositions(1), (QVector<double>{1, 1.25, 1.5, 1.75, 2}));
  // Grading has no effect on one cell
  EXPECT_EQ(settings.segmentPositions(2), (QVector<double>{0, 1}));
}

TEST(BlockMeshSettingsTest, ThinDomainStillGetsACell) {
  BlockMeshSettings settings;
  settings.fitToBounds({0, 1000, 0, 1000, 0, 0.001});
  EXPECT_EQ(settings.cells[2], 1);
  EXPECT_TRUE(settings.validationError().isEmpty());
}

TEST(CheckMeshReportTest, ParsesPassingOutput) {
  const CheckMeshReport report = CheckMeshReport::parse(kCheckMeshOk);
  EXPECT_TRUE(report.complete);
  EXPECT_TRUE(report.ok);
  EXPECT_EQ(report.points, 125);
  EXPECT_EQ(report.faces, 240);
  EXPECT_EQ(report.cells, 64);
  EXPECT_EQ(report.boundingBox, QStringLiteral("(0 0 0) (1 1 1)"));
  EXPECT_EQ(report.maxAspectRatio, 1.5);
  EXPECT_EQ(report.maxNonOrthogonality, 12.5);
  EXPECT_EQ(report.averageNonOrthogonality, 3.25);
  EXPECT_EQ(report.maxSkewness, 0.25);
}

TEST(CheckMeshReportTest, ParsesFailedChecks) {
  const CheckMeshReport report = CheckMeshReport::parse("    cells:            8\n\nFailed 2 mesh checks.\n\nEnd\n");
  EXPECT_TRUE(report.complete);
  EXPECT_FALSE(report.ok);
  EXPECT_EQ(report.failedChecks, 2);
}

TEST(CheckMeshReportTest, TruncatedOutputIsIncomplete) {
  EXPECT_FALSE(CheckMeshReport::parse("Create mesh for time = 0\n--> FOAM FATAL ERROR\n").complete);
}

// Set RYUJIN_TEST_BASHRC to an installed OpenFOAM's etc/bashrc to run this
TEST(MeshWorkflowInstallTest, GeneratedCaseIsAcceptedByRealBlockMeshAndCheckMesh) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_BASHRC is not set";

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred,
                   [&](const QString &message) { errors << message; });

  ASSERT_TRUE(project.newProject(dir.path(), "box", "simpleFoam"));
  workflow.setStlBounds({{"part", boundsList(-1, 3, 0.5, 1.5, 0, 2)}});
  workflow.setDomainValue("grading", 0, 2);

  workflow.generateMesh();
  ASSERT_TRUE(pumpUntil([&] { return !workflow.isBusy(); }, 60000));
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  ASSERT_TRUE(workflow.hasMesh());

  workflow.checkMesh();
  ASSERT_TRUE(pumpUntil([&] { return !workflow.isBusy(); }, 60000));
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();

  const QVariantMap report = workflow.checkReport();
  EXPECT_TRUE(report["ok"].toBool());
  EXPECT_EQ(report["cells"].toLongLong(), 20 * 5 * 10);
  EXPECT_EQ(report["boundingBox"].toString(), QStringLiteral("(-1.4 0.4 -0.2) (3.4 1.6 2.2)"));

  // The preview draws divisions where the real mesh has them
  const QByteArray points = readFile(project.caseDirectory() + "/constant/polyMesh/points");
  const QRegularExpression point(QStringLiteral(R"(^\((\S+) (\S+) (\S+)\)$)"),
                                 QRegularExpression::MultilineOption);
  QSet<double> meshX;
  for (auto it = point.globalMatch(QString::fromLatin1(points)); it.hasNext();)
    meshX.insert(it.next().captured(1).toDouble());
  const QVariantList previewX = workflow.preview()["x"].toList();
  ASSERT_EQ(meshX.size(), previewX.size());
  for (const QVariant &x : previewX) {
    bool found = false;
    for (const double candidate : meshX)
      found = found || std::abs(candidate - x.toDouble()) < 1e-5;
    EXPECT_TRUE(found) << x.toDouble();
  }
}
