#include "HistoryFixture.h"

#include "cfdengine/history/Operations.h"
#include "cfdengine/history/Snapshot.h"
#include "cfdengine/StlFile.h"

#include <QDir>
#include <QJsonArray>

// ── Snapshot ──

TEST(SnapshotTest, CopiedMovedAndAbsentPathsComeBackAsTheyWere) {
  QTemporaryDir project;
  ASSERT_TRUE(project.isValid());
  const QDir dir(project.path());
  dir.mkpath("case/system");
  dir.mkpath("case/meshSteps/block");
  HistoryFixture::writeFile(dir.filePath("case/system/controlDict"), "before");
  HistoryFixture::writeFile(dir.filePath("case/meshSteps/block/mesh"), "block");

  Snapshot snapshot;
  QString error;
  const QJsonObject document{{"geometry", QJsonArray{"geometry/a.stl"}}, {"snappyHexMesh", QJsonObject{{"layers", 3}}}};
  ASSERT_TRUE(snapshot.capture(dir.filePath(".storm/history/0001"), project.path(), document,
                               {"geometry", "snappyHexMesh/location", "snappyHexMesh/layers"}, {"case/system", "case/new.txt"},
                               {"case/meshSteps"}, &error))
      << error.toStdString();
  // Moved away at once; copied left in place
  EXPECT_FALSE(dir.exists("case/meshSteps"));
  EXPECT_TRUE(dir.exists("case/system/controlDict"));

  // The operation changes things
  HistoryFixture::writeFile(dir.filePath("case/system/controlDict"), "after");
  HistoryFixture::writeFile(dir.filePath("case/system/blockMeshDict"), "new");
  HistoryFixture::writeFile(dir.filePath("case/new.txt"), "created");

  // As the history keeps it on disk
  const Snapshot kept = Snapshot::fromJson(snapshot.directory(), snapshot.toJson());
  ASSERT_TRUE(kept.restoreFiles(project.path(), &error)) << error.toStdString();
  EXPECT_EQ(HistoryFixture::readFile(dir.filePath("case/system/controlDict")), QByteArray("before"));
  EXPECT_FALSE(dir.exists("case/system/blockMeshDict"));
  EXPECT_FALSE(dir.exists("case/new.txt"));
  EXPECT_EQ(HistoryFixture::readFile(dir.filePath("case/meshSteps/block/mesh")), QByteArray("block"));

  // Document entries: those it had, and those to remove
  EXPECT_EQ(kept.documentEntries().value("snappyHexMesh/layers").toInt(), 3);
  EXPECT_FALSE(kept.documentEntries().contains("snappyHexMesh/location"));
  QJsonObject later = document;
  Snapshot::setValueAt(later, "snappyHexMesh/location", QJsonArray{1, 2, 3});
  Snapshot::setValueAt(later, "snappyHexMesh/location", QJsonValue(QJsonValue::Undefined));
  EXPECT_FALSE(later["snappyHexMesh"].toObject().contains("location"));
  EXPECT_EQ(later["snappyHexMesh"].toObject()["layers"].toInt(), 3);
}

// ── Undoing operations ──

class HistoryTest : public HistoryFixture {};

TEST_F(HistoryTest, ARegionsPatchIsRenamedInTheSavedTimesAndBackOnUndo) {
  createProject();
  importStl();
  const QString caseDirectory = m_project.caseDirectory();
  for (const char *directory : {"constant/polyMesh", "constant/fluid/polyMesh", "100/fluid", "100/solid", "processor0/200/fluid", "0/fluid"})
    QDir().mkpath(caseDirectory + "/" + directory);
  const QByteArray boundary =
      "FoamFile\n{\n    class       polyBoundaryMesh;\n    object      boundary;\n}\n\n1\n(\n"
      "    port_0\n    {\n        type            patch;\n        nFaces          4;\n        startFace       10;\n    }\n)\n";
  writeFile(caseDirectory + "/constant/polyMesh/boundary", boundary);
  writeFile(caseDirectory + "/constant/fluid/polyMesh/boundary", boundary);
  // A binary field: its internal field's bytes stay as they are
  QByteArray binary("FoamFile\n{\n    format      binary;\n    class       volVectorField;\n}\n"
                    "internalField   nonuniform List<vector> 1(");
  binary.append(QByteArray::fromHex("00ff7f80c3a9fe0a7b0a"));
  binary.append(");\nboundaryField\n{\n    port_0\n    {\n        type            fixedValue;\n    }\n}\n");
  writeFile(caseDirectory + "/100/fluid/U", binary);
  writeFile(caseDirectory + "/processor0/200/fluid/p", "boundaryField\n{\n    port_0\n    {\n        type zeroGradient;\n    }\n}\n");
  // The starting fields are STORM's, and follow its settings when the case is written
  writeFile(caseDirectory + "/0/fluid/U", "boundaryField\n{\n    port_0\n    {\n    }\n}\n");
  // Another region's field of the name is not this patch
  writeFile(caseDirectory + "/100/solid/T", "boundaryField\n{\n    port_0\n    {\n    }\n}\n");

  ASSERT_TRUE(m_workflow.renameMeshPatch("fluid/port_0", "inlet")) << m_errors.join('\n').toStdString();
  QByteArray renamed = binary;
  renamed.replace("    port_0\n    {\n        type            fixedValue", "    inlet\n    {\n        type            fixedValue");
  EXPECT_EQ(readFile(caseDirectory + "/100/fluid/U"), renamed);
  EXPECT_TRUE(readFile(caseDirectory + "/processor0/200/fluid/p").contains("    inlet\n"));
  EXPECT_TRUE(readFile(caseDirectory + "/0/fluid/U").contains("port_0"));
  EXPECT_TRUE(readFile(caseDirectory + "/100/solid/T").contains("port_0"));
  EXPECT_TRUE(readFile(caseDirectory + "/constant/fluid/polyMesh/boundary").contains("    inlet\n"));

  ASSERT_TRUE(m_history.undo());
  EXPECT_EQ(readFile(caseDirectory + "/100/fluid/U"), binary);
  EXPECT_TRUE(readFile(caseDirectory + "/processor0/200/fluid/p").contains("    port_0\n"));
  EXPECT_TRUE(readFile(caseDirectory + "/constant/fluid/polyMesh/boundary").contains("    port_0\n"));

  // A compressed field cannot be renamed, so nothing is
  writeFile(caseDirectory + "/100/fluid/T.gz", "compressed");
  EXPECT_FALSE(m_workflow.renameMeshPatch("fluid/port_0", "inlet"));
  EXPECT_TRUE(readFile(caseDirectory + "/constant/fluid/polyMesh/boundary").contains("    port_0\n"));
  EXPECT_TRUE(readFile(caseDirectory + "/100/fluid/U") == binary);
}

TEST_F(HistoryTest, NothingToUndoInANewProject) {
  createProject();
  EXPECT_FALSE(m_history.canUndo());
  EXPECT_TRUE(m_history.undoLabel().isEmpty());
  EXPECT_FALSE(m_history.undo());
}

TEST_F(HistoryTest, UndoingAnImportRemovesTheStlAndBringsBackOneItReplaced) {
  createProject();
  importStl(stl({"one"}));
  importStl(stl({"two"}));
  const QString stored = projectPath("geometry/part.stl");
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Import STL part"));

  ASSERT_TRUE(m_history.undo());
  EXPECT_TRUE(readFile(stored).contains("one"));
  EXPECT_EQ(m_project.geometryFiles(), QStringList{stored});

  ASSERT_TRUE(m_history.undo());
  EXPECT_FALSE(QFile::exists(stored));
  EXPECT_TRUE(m_project.geometryFiles().isEmpty());
  EXPECT_FALSE(m_history.canUndo());
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
}

TEST_F(HistoryTest, UndoingAnStlEditPutsTheFileBack) {
  createProject();
  importStl();
  m_workflow.translateStl("part", 1, 0, 0);
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(readFile(projectPath("geometry/part.stl")).contains("transformed"));
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Translate part"));

  QVariantMap undone;
  QObject::connect(&m_history, &History::undone, [&](const QVariantMap &operation) { undone = operation; });
  ASSERT_TRUE(m_history.undo());
  EXPECT_FALSE(readFile(projectPath("geometry/part.stl")).contains("transformed"));
  EXPECT_EQ(undone["tab"].toString(), QStringLiteral("geometry"));
  EXPECT_EQ(undone["kind"].toString(), QStringLiteral("stlFile"));
  // The import is next
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Import STL part"));
}

TEST_F(HistoryTest, AFailedEditThatChangedNothingIsNotUndoable) {
  createProject();
  importStl(stl({"part"}, "failtransform"));
  m_workflow.translateStl("part", 1, 0, 0);
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Import STL part"));
  EXPECT_EQ(m_history.entries().size(), 1u);
}

TEST_F(HistoryTest, UndoingAPatchBringsBackThePatchesBeforeIt) {
  createProject();
  importStl(stl({"a", "b"}));
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"a"})) << m_errors.join(QChar(10)).toStdString();
  ASSERT_EQ(m_project.caseModel().stlPatches.value("part").size(), 2);
  m_workflow.setStlPatchType("part", "inlet", "outlet");
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Change the type of inlet"));

  ASSERT_TRUE(m_history.undo());
  EXPECT_EQ(m_project.caseModel().stlPatches.value("part").first().type, QStringLiteral("inlet"));
  ASSERT_TRUE(m_history.undo());
  EXPECT_TRUE(m_project.caseModel().stlPatches.value("part").isEmpty());
  // A refused change is no operation
  EXPECT_FALSE(m_workflow.createStlPatch("part", "inlet", {"nosuchpart"}));
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Import STL part"));
}

TEST_F(HistoryTest, UndoingABlockMeshRemovesTheMeshButNotLaterSettings) {
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(QFile::exists(casePath("constant/polyMesh/boundary")));
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Generate the background mesh"));
  // A setting, which is not an operation
  m_workflow.setSnappyValue("surfaceLevelMin", 3);

  int cleared = 0;
  QObject::connect(&m_workflow, &MeshWorkflow::meshCleared, [&] { ++cleared; });
  ASSERT_TRUE(m_history.undo());
  EXPECT_FALSE(QFile::exists(casePath("constant/polyMesh")));
  EXPECT_FALSE(QFile::exists(casePath("system/blockMeshDict")));
  EXPECT_TRUE(m_project.caseModel().meshMethod.isEmpty());
  EXPECT_EQ(m_project.caseModel().snappy.surfaceLevelMin, 3);
  EXPECT_EQ(cleared, 1);
  EXPECT_FALSE(m_workflow.hasMesh());
}

TEST_F(HistoryTest, UndoingSnappyBringsBackTheBlockItStartedFrom) {
  createProject();
  importStl();
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  ASSERT_EQ(m_project.caseModel().meshMethod, QStringLiteral("snappyHexMesh"));

  QStringList ready;
  QObject::connect(&m_workflow, &MeshWorkflow::meshReady, [&](const QString &directory) { ready << directory; });
  ASSERT_TRUE(m_history.undo());
  EXPECT_EQ(readFile(casePath("constant/polyMesh/boundary")), QByteArray("block\n"));
  EXPECT_FALSE(QFile::exists(casePath("constant/polyMesh/stages")));
  EXPECT_EQ(m_project.caseModel().meshMethod, QStringLiteral("blockMesh"));
  EXPECT_EQ(ready, QStringList{m_project.caseDirectory()});
  EXPECT_FALSE(QFile::exists(casePath("system/snappyHexMeshDict")));
}

TEST_F(HistoryTest, UndoingAStepGoesBackToTheStepBefore) {
  createProject();
  importStl();
  for (const char *step : {"block", "castellated", "snapped"}) {
    m_workflow.runSnappyStep(step);
    ASSERT_TRUE(waitForJob());
    ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  }
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Snap step"));
  ASSERT_TRUE(m_history.undo());
  EXPECT_EQ(readFile(casePath("constant/polyMesh/stages")), QByteArray("castellatedMesh\n"));
  EXPECT_FALSE(QFile::exists(casePath("meshSteps/snapped")));
  EXPECT_TRUE(QFile::exists(casePath("meshSteps/castellated")));

  // Again from the castellated mesh: the step repeated replaces the one undone
  m_workflow.runSnappyStep("snapped");
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_history.undo());
  ASSERT_TRUE(m_history.undo());
  EXPECT_EQ(readFile(casePath("constant/polyMesh/boundary")), QByteArray("block\n"));
  ASSERT_TRUE(m_history.undo());
  EXPECT_FALSE(QFile::exists(casePath("constant/polyMesh")));
  EXPECT_FALSE(QFile::exists(casePath("meshSteps/block")));
}

TEST_F(HistoryTest, UndoingADeleteBringsTheMeshBack) {
  createProject();
  importStl();
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  m_workflow.cleanMesh();
  ASSERT_FALSE(m_workflow.hasMesh());
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Delete the mesh"));

  ASSERT_TRUE(m_history.undo());
  EXPECT_TRUE(m_workflow.hasMesh());
  EXPECT_TRUE(QFile::exists(casePath("constant/polyMesh/stages")));
  EXPECT_TRUE(QFile::exists(casePath("meshSteps/block/constant/polyMesh/boundary")));
  EXPECT_EQ(m_project.caseModel().meshMethod, QStringLiteral("snappyHexMesh"));
}

TEST_F(HistoryTest, UndoingFeatureEdgesRemovesWhatTheyMade) {
  createProject();
  importStl();
  m_workflow.extractFeatureEdges();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  ASSERT_TRUE(QFile::exists(casePath("featureEdges/part.vtm")));
  QStringList shown{"before"};
  QObject::connect(&m_workflow, &MeshWorkflow::featureEdgesReady,
                   [&](const QString &, const QStringList &files) { shown = files; });
  ASSERT_TRUE(m_history.undo());
  EXPECT_FALSE(QFile::exists(casePath("featureEdges")));
  EXPECT_TRUE(shown.isEmpty());
}

TEST_F(HistoryTest, NothingIsUndoneWhileAJobRuns) {
  createProject();
  importStl();
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(m_workflow.isBusy());
  EXPECT_FALSE(m_history.canUndo());
  EXPECT_FALSE(m_history.undoBlockedReason().isEmpty());
  EXPECT_FALSE(m_history.undo());
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(m_history.canUndo());
}

TEST_F(HistoryTest, UndoingARunAsksFirstAndDeletesTheSolution) {
  createProject();
  ASSERT_TRUE(m_history.run(std::make_unique<SolveOperation>(), [&] {
    return QDir(m_project.caseDirectory()).mkpath("0.5") && QDir(m_project.caseDirectory()).mkpath("processor0/1");
  }));
  QDir(m_project.caseDirectory()).mkpath("0");
  EXPECT_FALSE(m_history.undoWarning().isEmpty());

  EXPECT_FALSE(m_history.undo(false));
  EXPECT_TRUE(QFile::exists(casePath("0.5")));
  ASSERT_TRUE(m_history.undo(true));
  EXPECT_FALSE(QFile::exists(casePath("0.5")));
  EXPECT_FALSE(QFile::exists(casePath("processor0/1")));
  EXPECT_TRUE(QFile::exists(casePath("0")));
}

TEST_F(HistoryTest, TheHistorySurvivesReopeningAndKeepsOnlyTheNewestSnapshots) {
  createProject();
  importStl(stl({"a", "b"}));
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"a"})) << m_errors.join(QChar(10)).toStdString();
  for (int i = 0; i < History::kLimit + 2; ++i)
    m_workflow.setStlPatchType("part", "inlet", i % 2 ? "inlet" : "outlet");
  int undoable = 0;
  for (const auto &entry : m_history.entries())
    undoable += entry->undoable ? 1 : 0;
  EXPECT_EQ(undoable, History::kLimit);
  // The rest are neither undoable nor exported, so they go
  EXPECT_EQ(m_history.entries().size(), size_t(History::kLimit));
  const QString type = m_project.caseModel().stlPatches.value("part").first().type;

  ProjectManager reopened;
  History history(&reopened, nullptr);
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  EXPECT_TRUE(history.canUndo());
  EXPECT_EQ(history.undoLabel(), QStringLiteral("Change the type of inlet"));
  ASSERT_TRUE(history.undo());
  EXPECT_NE(reopened.caseModel().stlPatches.value("part").first().type, type);
}

namespace {
// Like renumberMesh -overwrite: the mesh in constant, ordered anew
const char *const kFakeRenumberMesh = "echo \"renumberMesh $*\" >> ran\n"
                                      "test -d constant/polyMesh || exit 1\n"
                                      "echo renumbered >> constant/polyMesh/boundary\n";
} // namespace

TEST_F(HistoryTest, UndoingARenumberingBringsBackTheMeshInItsOldOrder) {
  m_install.addProgram("renumberMesh", kFakeRenumberMesh);
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());

  m_workflow.renumberCurrentMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran().mid(ran().size() - 2), (QStringList{"renumberMesh -overwrite -no-fields", "checkMesh"}));
  EXPECT_EQ(readFile(casePath("constant/polyMesh/boundary")), QByteArray("block\nrenumbered\n"));
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Renumber the mesh"));

  ASSERT_TRUE(m_history.undo());
  EXPECT_EQ(readFile(casePath("constant/polyMesh/boundary")), QByteArray("block\n"));
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Generate the background mesh"));
}

// Merging patches of a split region changes its mesh in place and saves the merge: undone,
// the region's mesh and the project's merges are as they were
TEST_F(HistoryTest, UndoingAPatchMergeBringsBackTheRegionsMeshAndForgetsTheMerge) {
  // Drops the merged patches from the region's boundary, as the real one does
  m_install.addProgram("createPatch", "echo \"createPatch $*\" >> ran\n"
                                      "grep -v stray constant/$2/polyMesh/boundary > b && mv b constant/$2/polyMesh/boundary\n");
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  // A mesh split into two regions
  SnappySettings settings = m_project.caseModel().snappy;
  MeshRegion heater;
  heater.name = "heater";
  heater.type = "solid";
  heater.hasLocation = true;
  settings.regions.append(heater);
  m_project.setSnappy(settings);
  const QByteArray boundary = "2\n(\n    walls { type wall; nFaces 40; startFace 1; }\n    stray { type wall; nFaces 3; startFace 41; }\n)\n";
  for (const char *region : {"fluid", "heater"}) {
    QDir().mkpath(casePath(QStringLiteral("constant/%1/polyMesh").arg(region)));
    writeFile(casePath(QStringLiteral("constant/%1/polyMesh/boundary").arg(region)), boundary);
    writeFile(casePath(QStringLiteral("constant/%1/polyMesh/cellRegionAddressing").arg(region)), "x");
  }

  ASSERT_TRUE(m_workflow.mergeMeshPatches("heater", {"stray"}, "walls"));
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran().last(), "createPatch -region heater -overwrite");
  EXPECT_FALSE(readFile(casePath("constant/heater/polyMesh/boundary")).contains("stray"));
  EXPECT_EQ(m_project.caseModel().snappy.patchMerges.size(), 1);
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Merge mesh patches"));

  ASSERT_TRUE(m_history.undo());
  EXPECT_EQ(readFile(casePath("constant/heater/polyMesh/boundary")), boundary);
  EXPECT_TRUE(m_project.caseModel().snappy.patchMerges.isEmpty());
  EXPECT_EQ(m_project.caseModel().snappy.regions.size(), 1);
}

TEST_F(HistoryTest, MergedStepsAreRenumberedAsAnOperationOfTheirOwnWhenAsked) {
  m_install.addProgram("renumberMesh", kFakeRenumberMesh);
  createProject();
  importStl();
  m_workflow.setRenumberMesh(true);
  // Each step's mesh is not renumbered: a later step starts from it
  for (const char *step : {"block", "castellated", "snapped"}) {
    m_workflow.runSnappyStep(step);
    ASSERT_TRUE(waitForJob());
    ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  }
  EXPECT_FALSE(ran().join('\n').contains("renumberMesh"));

  m_workflow.mergeSnappySteps();
  // It starts once the merge is recorded
  ASSERT_TRUE(pumpUntil([&] {
    return ran().contains("renumberMesh -overwrite -no-fields") && ran().last() == "checkMesh" && !m_workflow.isBusy();
  })) << ran().join(", ").toStdString() << " | " << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran().mid(ran().size() - 2), (QStringList{"renumberMesh -overwrite -no-fields", "checkMesh"}));
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Renumber the mesh"));
  ASSERT_TRUE(m_history.undo());
  EXPECT_FALSE(readFile(casePath("constant/polyMesh/boundary")).contains("renumbered"));
}

TEST_F(HistoryTest, MergingTheStepsIsAnOperation) {
  createProject();
  importStl();
  for (const char *step : {"block", "castellated", "snapped"}) {
    m_workflow.runSnappyStep(step);
    ASSERT_TRUE(waitForJob());
  }
  // Its snapshot moves the steps' copies aside before it runs, which once made it refuse
  m_workflow.mergeSnappySteps();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Merge the steps"));
  EXPECT_FALSE(QFile::exists(casePath("meshSteps/snapped")));
  EXPECT_EQ(ran().last(), QStringLiteral("checkMesh"));

  ASSERT_TRUE(m_history.undo());
  EXPECT_TRUE(QFile::exists(casePath("meshSteps/snapped")));
}

TEST_F(HistoryTest, SplittingAnStlByAPlaneAddsItsHalfAndUndoingTakesItAway) {
  createProject();
  // A closed unit cube, its x = 0 face the part "inlet"
  const auto quad = [](const char *a, const char *b, const char *c, const char *d) {
    const auto facet = [](const char *p, const char *q, const char *r) {
      return QByteArray(" facet normal 0 0 0\n  outer loop\n   vertex ") + p + "\n   vertex " + q + "\n   vertex " + r +
             "\n  endloop\n endfacet\n";
    };
    return facet(a, b, c) + facet(a, c, d);
  };
  const QByteArray cube = "solid inlet\n" + quad("0 0 0", "0 0 1", "0 1 1", "0 1 0") + "endsolid inlet\nsolid walls\n" +
                          quad("1 0 0", "1 1 0", "1 1 1", "1 0 1") + quad("0 0 0", "1 0 0", "1 0 1", "0 0 1") +
                          quad("0 1 0", "0 1 1", "1 1 1", "1 1 0") + quad("0 0 0", "0 1 0", "1 1 0", "1 0 0") +
                          quad("0 0 1", "1 0 1", "1 1 1", "0 1 1") + "endsolid walls\n";
  importStl(cube);
  ASSERT_TRUE(stlClosure(projectPath("geometry/part.stl")).closed());
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"inlet"}));
  m_workflow.setLocationInMesh(0, 0.5);
  m_workflow.setLocationInMesh(1, 0.25);
  m_workflow.setLocationInMesh(2, 0.5);
  QString added;
  QObject::connect(&m_workflow, &MeshWorkflow::geometrySplit, [&](const QString &id, const QString &) { added = id; });

  // Keeping y >= 0.5: the location, at y = 0.25, moves to its mirror image
  m_workflow.splitGeometry("part", "stl", {0, 0.5, 0}, {0, 1, 0}, "symmetry");
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(added, QStringLiteral("part_half"));
  EXPECT_TRUE(stlClosure(projectPath("geometry/part_half.stl")).closed());
  EXPECT_TRUE(m_project.isSuppressed("part"));
  EXPECT_EQ(m_project.meshedGeometryFiles(), QStringList{projectPath("geometry/part_half.stl")});
  const auto patches = m_project.caseModel().stlPatches.value("part_half");
  QStringList names;
  for (const StlPatch &patch : patches)
    names << patch.name + ":" + patch.type;
  EXPECT_EQ(names, QStringList({"inlet:inlet", "symmetry:symmetry", "part_half_rest:wall"}));
  EXPECT_NEAR(m_project.caseModel().snappy.location[1], 0.75, 1e-12);
  ASSERT_TRUE(m_history.canUndo());
  EXPECT_EQ(m_history.undoLabel(), QStringLiteral("Split part by a plane"));

  ASSERT_TRUE(m_history.undo(false));
  EXPECT_FALSE(QFile::exists(projectPath("geometry/part_half.stl")));
  EXPECT_FALSE(m_project.isSuppressed("part"));
  EXPECT_FALSE(m_project.caseModel().stlPatches.contains("part_half"));
  EXPECT_NEAR(m_project.caseModel().snappy.location[1], 0.25, 1e-12);
}

TEST_F(HistoryTest, APlaneThatMissesTheStlIsRefusedAndLeavesNothingToUndo) {
  createProject();
  importStl();
  const QString before = m_history.undoLabel();
  m_workflow.splitGeometry("part", "stl", {0, 0, 5}, {0, 0, 1}, "symmetry");
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_EQ(m_history.undoLabel(), before);
  EXPECT_FALSE(m_project.isSuppressed("part"));
}
