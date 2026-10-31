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

// Behaves like the real one, which reports success and writes an empty mesh for
// a file it cannot understand: an empty file here stands for that
const char *const kFakeFluentMeshToFoam = R"(for last; do :; done
test -f system/controlDict || exit 3
test -f "$last" || exit 1
grep -q fail "$last" && { mkdir -p constant/polyMesh; touch constant/polyMesh/partial; exit 1; }
echo "$@" > args
mkdir -p constant/polyMesh
touch constant/polyMesh/boundary
if [ -s "$last" ]; then cells=8; else cells=0; fi
echo "note \"nPoints:27  nCells:$cells  nFaces:36  nInternalFaces:12\";" > constant/polyMesh/owner
)";

} // namespace

class MeshWorkflowTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_dir.isValid());
    m_install.addProgram("blockMesh", "test -f system/blockMeshDict && test -f system/controlDict || exit 3\n"
                                      "mkdir -p constant/polyMesh && touch constant/polyMesh/boundary\n");
    m_install.addProgram("checkMesh", QByteArray("cat <<'EOF'\n") + kCheckMeshOk + "EOF\n");
    m_install.addProgram("fluentMeshToFoam", kFakeFluentMeshToFoam);
    m_runner.setFoamBashrc(m_install.bashrc());
    QObject::connect(&m_workflow, &MeshWorkflow::meshCleared, [this] { ++m_meshCleared; });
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
  int m_meshCleared = 0;

  QString fluentFile(const QByteArray &contents = "mesh", const QString &name = "part.msh") {
    const QString path = m_dir.filePath(name);
    writeFile(path, contents);
    return path;
  }
  QString polyMesh() const { return m_project.caseDirectory() + "/constant/polyMesh"; }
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

TEST_F(MeshWorkflowTest, MovingAFaceChangesOnlyThatSideToATidyValue) {
  createProject();
  importStl("part", boundsList(0, 1, 0, 1, 0, 1));
  int changes = 0;
  QObject::connect(&m_workflow, &MeshWorkflow::domainChanged, [&] { ++changes; });
  const QVariantList before = m_workflow.domain()["cells"].toList();

  m_workflow.moveFace(0, -0.5123456);
  EXPECT_EQ(m_project.caseModel().blockMesh.min[0], -0.51);
  EXPECT_EQ(m_project.caseModel().blockMesh.max[0], 1.1);
  EXPECT_EQ(m_workflow.domain()["cells"].toList(), before);

  m_workflow.moveFace(5, 3.14159);
  EXPECT_EQ(m_project.caseModel().blockMesh.max[2], 3.14);
  EXPECT_EQ(changes, 2);

  // No change in value, no redraw
  m_workflow.moveFace(5, 3.141);
  EXPECT_EQ(changes, 2);
}

TEST_F(MeshWorkflowTest, MovedFaceStopsShortOfTheOppositeSideHoweverLongTheDrag) {
  createProject();
  importStl("part", boundsList(0, 1, 0, 1, 0, 1));
  const BlockMeshSettings &settings = m_project.caseModel().blockMesh;

  // A drag sends a position for every mouse move
  for (int move = 0; move < 100; ++move) {
    m_workflow.moveFace(0, 50);
    m_workflow.moveFace(3, -50);
    ASSERT_TRUE(m_workflow.domainError().isEmpty()) << move;
  }
  EXPECT_FALSE(m_workflow.preview().isEmpty());
  EXPECT_NEAR(settings.max[0] - settings.min[0], 0.012, 0.002);
  EXPECT_NEAR(settings.max[1] - settings.min[1], 0.012, 0.002);

  // And it can be pulled back out
  m_workflow.moveFace(0, -1);
  EXPECT_EQ(settings.min[0], -1);
}

TEST_F(MeshWorkflowTest, ThinSideStaysValidWhenMovedInward) {
  createProject();
  importStl("part", boundsList(0, 1000, 0, 1000, 0, 0.001));
  const BlockMeshSettings &settings = m_project.caseModel().blockMesh;
  m_workflow.setDomainValue("min", 2, 0);
  m_workflow.setDomainValue("max", 2, 0.001);

  m_workflow.moveFace(4, 50);

  EXPECT_LT(settings.min[2], settings.max[2]);
  EXPECT_TRUE(m_workflow.domainError().isEmpty());
}

TEST_F(MeshWorkflowTest, MovingAFaceWorksAtAnyScaleAndNeedsADomain) {
  createProject();
  m_workflow.moveFace(0, 1);
  EXPECT_FALSE(m_project.caseModel().blockMesh.hasDomain);

  importStl("part", boundsList(0, 0.001, 0, 5000, 0, 1));
  m_workflow.moveFace(1, 0.00123456);
  EXPECT_NEAR(m_project.caseModel().blockMesh.max[0], 0.00123, 1e-12);
  m_workflow.moveFace(3, 7654.3);
  EXPECT_EQ(m_project.caseModel().blockMesh.max[1], 7650);
}

TEST_F(MeshWorkflowTest, FacesOfAnImportedMeshDoNotMove) {
  createProject();
  importStl("part", boundsList(0, 1, 0, 1, 0, 1));
  m_workflow.importFluentMesh(fluentFile(), 1);
  ASSERT_TRUE(waitForJob());
  const double before = m_project.caseModel().blockMesh.min[0];

  m_workflow.moveFace(0, -5);

  EXPECT_EQ(m_project.caseModel().blockMesh.min[0], before);
}

TEST_F(MeshWorkflowTest, PatchNamesReachTheDictionaryAndAreSavedWithTheProject) {
  createProject();
  importStl();
  m_workflow.setPatchName(0, "inlet");
  m_workflow.setPatchName(1, "outlet");
  for (int side = 2; side < 6; ++side)
    m_workflow.setPatchName(side, "farfield");
  EXPECT_EQ(m_workflow.preview()["patches"].toStringList()[0], QStringLiteral("inlet"));

  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());

  const QByteArray dict = readFile(dictPath());
  EXPECT_TRUE(dict.contains("    inlet { type patch; faces ((0 4 7 3)); }\n"));
  EXPECT_TRUE(dict.contains("    outlet { type patch; faces ((2 6 5 1)); }\n"));
  EXPECT_TRUE(dict.contains("    farfield { type patch; faces ((1 5 4 0) (3 7 6 2) (0 3 2 1) (4 5 6 7)); }\n"));
  EXPECT_FALSE(dict.contains("xMin"));

  const QString file = m_project.filePath();
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(file));
  EXPECT_EQ(reopened.caseModel().blockMesh.patches[5], QStringLiteral("farfield"));
}

TEST_F(MeshWorkflowTest, DefaultPatchesAreTheSideNamesAlsoForOlderProjects) {
  createProject();
  importStl();
  EXPECT_TRUE(renderBlockMeshDict(m_project.caseModel().blockMesh).contains("    zMax { type patch; faces ((4 5 6 7)); }\n"));

  QJsonObject older = m_project.caseModel().blockMesh.toJson();
  older.remove("patches");
  EXPECT_EQ(BlockMeshSettings::fromJson(older).patches, BlockMeshSettings::defaultPatchNames());
}

TEST_F(MeshWorkflowTest, UnusablePatchNameBlocksGeneration) {
  createProject();
  importStl();
  for (const char *name : {"", "two words", "semi;colon", "1st", "a{b"}) {
    m_workflow.setPatchName(0, name);
    EXPECT_FALSE(m_workflow.blockedReason().isEmpty()) << name;
    EXPECT_TRUE(m_workflow.preview().isEmpty()) << name;
  }
  m_workflow.setPatchName(0, "_in-let.1");
  EXPECT_TRUE(m_workflow.blockedReason().isEmpty());
}

TEST_F(MeshWorkflowTest, ImportedMeshNeedsNoStlAndBlocksBlockMesh) {
  createProject();
  m_workflow.importFluentMesh(fluentFile(), 1);
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();

  EXPECT_TRUE(m_workflow.hasMesh());
  EXPECT_EQ(m_meshReady, QStringList{m_project.caseDirectory()});
  EXPECT_EQ(m_workflow.importedMesh()["file"].toString(), QStringLiteral("part.msh"));
  EXPECT_FALSE(m_project.isModified());
  EXPECT_FALSE(m_workflow.blockedReason().isEmpty());

  // A generated mesh and its settings cannot replace it
  importStl();
  EXPECT_FALSE(m_project.caseModel().blockMesh.hasDomain);
  EXPECT_TRUE(m_workflow.preview().isEmpty());
  m_workflow.setDomainValue("cells", 0, 5);
  m_workflow.setPatchName(0, "inlet");
  EXPECT_EQ(m_project.caseModel().blockMesh.patches[0], QStringLiteral("xMin"));
  m_workflow.generateMesh();
  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_FALSE(QFile::exists(dictPath()));

  // Check still works on it
  m_workflow.checkMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(m_workflow.checkReport()["ok"].toBool());
}

TEST_F(MeshWorkflowTest, ScaleIsPassedOnlyWhenNeededAndMustBePositive) {
  createProject();
  m_workflow.importFluentMesh(fluentFile(), 1);
  ASSERT_TRUE(waitForJob());
  const QString source = m_dir.filePath("part.msh");
  EXPECT_EQ(readFile(m_project.caseDirectory() + "/args").trimmed(), source.toUtf8());

  m_workflow.importFluentMesh(source, 0.001);
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(readFile(m_project.caseDirectory() + "/args").trimmed(), "-scale 0.001 " + source.toUtf8());
  EXPECT_EQ(m_workflow.importedMesh()["scale"].toDouble(), 0.001);

  m_workflow.importFluentMesh(source, 0);
  EXPECT_FALSE(m_workflow.isBusy());
  EXPECT_EQ(m_errors.size(), 1);
}

TEST_F(MeshWorkflowTest, SourcePathOpenFoamCannotReadIsConvertedFromATemporaryCopy) {
  createProject();
  ASSERT_TRUE(QDir(m_dir.path()).mkpath("with space"));
  m_workflow.importFluentMesh(fluentFile("mesh", "with space/my part.msh"), 1);
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();

  EXPECT_EQ(readFile(m_project.caseDirectory() + "/args").trimmed(), "importing.msh");
  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/importing.msh"));
  EXPECT_EQ(m_workflow.importedMesh()["file"].toString(), QStringLiteral("my part.msh"));
}

TEST_F(MeshWorkflowTest, FileWithNoMeshIsReportedAndKeepsTheCurrentMesh) {
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  writeFile(polyMesh() + "/marker", "generated");
  m_meshReady.clear();

  // The converter reports success for this one
  m_workflow.importFluentMesh(fluentFile(""), 1);
  ASSERT_TRUE(waitForJob());

  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_TRUE(QFile::exists(polyMesh() + "/marker"));
  EXPECT_FALSE(QFile::exists(polyMesh() + "/owner"));
  EXPECT_FALSE(QDir(polyMesh() + ".beforeImport").exists());
  EXPECT_TRUE(m_workflow.importedMesh().isEmpty());
  EXPECT_TRUE(m_meshReady.isEmpty());
  EXPECT_TRUE(m_workflow.blockedReason().isEmpty());
}

TEST_F(MeshWorkflowTest, FailedConversionKeepsTheCurrentMesh) {
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  writeFile(polyMesh() + "/marker", "generated");

  m_workflow.importFluentMesh(fluentFile("fail"), 1);
  ASSERT_TRUE(waitForJob());

  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_TRUE(QFile::exists(polyMesh() + "/marker"));
  EXPECT_FALSE(QFile::exists(polyMesh() + "/partial"));
  EXPECT_TRUE(m_workflow.importedMesh().isEmpty());
}

TEST_F(MeshWorkflowTest, SuccessfulImportLeavesNoFileFromTheOldMesh) {
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  writeFile(polyMesh() + "/cellZones", "stale");

  m_workflow.importFluentMesh(fluentFile(), 1);
  ASSERT_TRUE(waitForJob());

  EXPECT_FALSE(QFile::exists(polyMesh() + "/cellZones"));
  EXPECT_FALSE(QDir(polyMesh() + ".beforeImport").exists());
}

TEST_F(MeshWorkflowTest, ReopeningAnImportedMeshKeepsItAndItsSource) {
  createProject();
  m_workflow.importFluentMesh(fluentFile(), 0.01);
  ASSERT_TRUE(waitForJob());
  m_meshReady.clear();

  ASSERT_TRUE(m_project.openProject(m_project.filePath()));

  EXPECT_EQ(m_meshReady.size(), 1);
  EXPECT_EQ(m_workflow.importedMesh()["scale"].toDouble(), 0.01);
  EXPECT_FALSE(m_workflow.blockedReason().isEmpty());
}

TEST_F(MeshWorkflowTest, RemovingAnImportedMeshAllowsGeneratingAgain) {
  createProject();
  m_workflow.importFluentMesh(fluentFile(), 1);
  ASSERT_TRUE(waitForJob());
  importStl();
  m_meshCleared = 0;

  m_workflow.removeImportedMesh();

  EXPECT_FALSE(m_workflow.hasMesh());
  EXPECT_TRUE(m_workflow.importedMesh().isEmpty());
  EXPECT_EQ(m_meshCleared, 1);
  EXPECT_FALSE(m_project.isModified());
  // The STL imported in the meantime now sets the domain
  EXPECT_TRUE(m_project.caseModel().blockMesh.hasDomain);
  EXPECT_TRUE(m_workflow.blockedReason().isEmpty());
  EXPECT_TRUE(QFile::exists(m_dir.filePath("part.msh")));

  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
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

// Set RYUJIN_TEST_BASHRC to an installed OpenFOAM's etc/bashrc to run this
TEST(MeshWorkflowInstallTest, NamedPatchesSurviveARoundTripThroughARealFluentMesh) {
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
  const auto finish = [&] { return pumpUntil([&] { return !workflow.isBusy(); }, 60000); };

  // Generate with named patches, and write that mesh as a Fluent file
  ASSERT_TRUE(project.newProject(dir.path(), "source", "simpleFoam"));
  workflow.setStlBounds({{"part", boundsList(0, 1, 0, 1, 0, 1)}});
  workflow.setPatchName(0, "inlet");
  workflow.setPatchName(1, "out-let.1");
  for (int side = 2; side < 6; ++side)
    workflow.setPatchName(side, "farfield");
  workflow.generateMesh();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  const QByteArray generated = readFile(project.caseDirectory() + "/constant/polyMesh/boundary");
  EXPECT_TRUE(generated.contains("out-let.1"));
  EXPECT_TRUE(generated.contains("farfield"));
  EXPECT_FALSE(generated.contains("xMin"));

  ASSERT_TRUE(runner.run("foamMeshToFluent", {}, project.caseDirectory()));
  ASSERT_TRUE(pumpUntil([&] { return !runner.isRunning(); }, 60000));
  ASSERT_TRUE(QDir(dir.path()).mkpath("not readable"));
  const QString fluent = dir.filePath("not readable/my mesh.msh");
  ASSERT_TRUE(QFile::copy(project.caseDirectory() + "/fluentInterface/case.msh", fluent));

  // Import it, from a path OpenFOAM cannot read, into a new project
  ASSERT_TRUE(project.newProject(dir.path(), "imported", "simpleFoam"));
  workflow.importFluentMesh(fluent, 0.5);
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  const QByteArray imported = readFile(project.caseDirectory() + "/constant/polyMesh/boundary");
  EXPECT_TRUE(imported.contains("inlet"));
  EXPECT_TRUE(imported.contains("farfield"));

  workflow.checkMesh();
  ASSERT_TRUE(finish());
  const QVariantMap report = workflow.checkReport();
  EXPECT_TRUE(report["ok"].toBool());
  EXPECT_EQ(report["boundingBox"].toString(), QStringLiteral("(-0.05 -0.05 -0.05) (0.55 0.55 0.55)"));

  // The real converter's answer to something that is not a mesh: exit 0, no cells
  const QByteArray goodMesh = readFile(project.caseDirectory() + "/constant/polyMesh/points");
  writeFile(dir.filePath("bad.msh"), "not a mesh\n");
  workflow.importFluentMesh(dir.filePath("bad.msh"), 1);
  ASSERT_TRUE(finish());
  EXPECT_EQ(errors.size(), 1);
  EXPECT_EQ(readFile(project.caseDirectory() + "/constant/polyMesh/points"), goodMesh);
  EXPECT_EQ(workflow.importedMesh()["file"].toString(), QStringLiteral("my mesh.msh"));
}
