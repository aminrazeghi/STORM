#include "FakeFoamInstall.h"
#include "ProjectManager.h"
#include "cfdengine/StlFile.h"
#include "cfdengine/CaseWriter.h"
#include "cfdengine/CheckMeshReport.h"
#include "cfdengine/DictRenderer.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/MeshWorkflow.h"

#include <QEventLoop>
#include <QFile>
#include <QTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>

#include <cmath>
#include <cstring>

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

// ansysToFoam -scale <factor> <file>: a mesh of 8 cells from any file
const char *const kFakeAnsysToFoam = R"SH(test -f system/controlDict || exit 3
for last; do :; done
test -f "$last" || exit 1
echo "ansysToFoam $1 $2 $(basename "$last")" >> ran
mkdir -p constant/polyMesh
printf '4\n(\n    patch1\n    {\n        type patch;\n    }\n    patch2\n    {\n        type patch;\n    }\n    patch3\n    {\n        type patch;\n    }\n    patch4\n    {\n        type patch;\n    }\n)\n' > constant/polyMesh/boundary
echo 'note "nPoints:27  nCells:8  nFaces:36  nInternalFaces:12";' > constant/polyMesh/owner
)SH";

// Like the real one: a region per cellZone of locationsInMesh, its mesh in constant/<name>,
// and the map of each cell's region in 0/ and constant/; its log's tables as v2606's
const char *const kFakeSplitMeshRegions = R"SH(echo "splitMeshRegions $*" >> ran
names=$(sed -n '/locationsInMesh/,/);/p' system/snappyHexMeshDict | grep -o ') [A-Za-z0-9_]*)$' | sed 's/^) //; s/)$//')
mkdir -p 0
echo x > 0/cellToRegion
echo x > constant/cellToRegion
printf 'Region\tCells\n------\t-----\n'
i=0; for n in $names; do printf '%s\t4\n' $i; i=$((i+1)); done
printf '\nRegion\tZone\tName\n------\t----\t----\n'
i=0
for n in $names; do
  printf '%s\t(%s)\t%s\n' $i $i $n
  mkdir -p constant/$n/polyMesh 0/$n
  touch constant/$n/polyMesh/owner constant/$n/polyMesh/cellRegionAddressing
  echo x > 0/$n/cellToRegion
  mkdir -p system/$n
  printf '/* v2412 */\nFoamFile\n{\n    version 2.0;\n    object fvSchemes;\n}\n// * * //\n\ndivSchemes\n{\n}\n\ngradSchemes\n{\n}\n' > system/$n/fvSchemes
  printf 'FoamFile\n{\n    object fvSolution;\n}\n\n' > system/$n/fvSolution
  i=$((i+1))
done
printf '\nInterface\tRegion\tRegion\tFaces\n---------\t------\t------\t-----\n0\t\t0\t1\t6\n\n'
)SH";

const char *const kFakeSurfaceCheck = R"SH(test -f "$1" || exit 2
echo surfaceCheck >> ran
echo "Triangles    : 12 in 1 region(s)"
if grep -q open "$1"; then
  echo "Surface is not closed since not all edges (7) connected to two faces:"
else
  echo "Surface is closed. All edges connected to two faces."
fi
)SH";

// Like the real one, which exits 0 for a mesh missing the patches it should have.
// The STL's text decides what the mesh is.
const char *const kFakeSnappyHexMesh = R"SH(test -f system/snappyHexMeshDict || exit 3
test "$1" = "-overwrite" || exit 4
stages=$(grep -E '^(castellatedMesh|snap|addLayers) +true;' system/snappyHexMeshDict | awk '{printf "%s ", $1}')
echo "snappyHexMesh $2 $stages" | sed 's/  */ /g; s/ $//' >> ran
stl=$(ls constant/triSurface/*.stl | head -1)
grep -q fatal "$stl" && { echo '--> FOAM FATAL ERROR: (openfoam-2606)'; echo 'Point (1 2 3) is not inside the mesh.'; echo; echo '    From somewhere'; exit 1; }
surface=$(basename "$stl" .stl)
outer=100; part=50; cells=8
grep -q inside "$stl" && outer=0
grep -q missed "$stl" && part=0
grep -q empty "$stl" && cells=0
{
  echo 3; echo '('
  echo "xMin { type patch; nFaces $outer; startFace 1; }"
  echo "$surface"; echo '{'; echo '    type wall;'; echo "    nFaces $part;"; echo '}'
  echo ')'
} > boundary.new
echo "note \"nPoints:27  nCells:$cells  nFaces:36  nInternalFaces:12\";" > owner.new
echo "$stages" > stage.new
if [ "$2" = "-parallel" ]; then
  for p in processor0 processor1; do
    mkdir -p $p/constant/polyMesh
    cp boundary.new $p/constant/polyMesh/boundary; cp owner.new $p/constant/polyMesh/owner
    cp stage.new $p/constant/polyMesh/stage
  done
else
  mkdir -p constant/polyMesh
  cp boundary.new constant/polyMesh/boundary; cp owner.new constant/polyMesh/owner
  cat stage.new >> constant/polyMesh/stages
fi
rm boundary.new owner.new stage.new
)SH";

const char *const kFakeDecomposePar = R"SH(test -f system/decomposeParDict || exit 3
test -f constant/polyMesh/boundary || exit 4
test "$1" = "-force" || exit 5
# The mesh alone: the case's 0/ names the finished mesh's patches, not the block's
test "$2" = "-no-fields" || exit 6
echo decomposePar >> ran
)SH";

const char *const kFakeReconstructParMesh = R"SH(test "$1" = "-constant" || exit 4
echo reconstructParMesh >> ran
test -f processor0/constant/polyMesh/boundary || exit 5
mkdir -p constant/polyMesh
cp processor0/constant/polyMesh/boundary processor0/constant/polyMesh/owner constant/polyMesh/
cat processor0/constant/polyMesh/stage >> constant/polyMesh/stages
)SH";

// Copies its input to its output, as the real one does with new coordinates
const char *const kFakeSurfaceTransformPoints = R"SH(echo "surfaceTransformPoints $*" >> ran
for out; do :; done
in=stlEditing.in.stl
test -f "$in" || exit 2
grep -q failtransform "$in" && { echo '--> FOAM FATAL ERROR: (openfoam-2606)'; echo 'Cannot transform.'; echo; echo '    From somewhere'; exit 1; }
grep -q writesnothing "$in" && { : > "$out"; exit 0; }
{ cat "$in"; echo transformed; } > "$out"
)SH";

// Like the real one, reading the .stlb copy as binary: an ASCII file of one solid
const char *const kFakeSurfaceConvert = R"SH(echo "surfaceConvert $*" >> ran
case "$1" in *.stlb) ;; *) exit 3 ;; esac
grep -q failconvert "$1" && { echo '--> FOAM FATAL ERROR: (openfoam-2606)'; echo 'Cannot read.'; exit 1; }
printf 'solid patch0\n facet normal 0 0 1\n  outer loop\n   vertex 0 0 0\n   vertex 1 0 0\n   vertex 0 1 0\n  endloop\n endfacet\nendsolid patch0\n' > "$2"
)SH";

// A binary STL of one triangle per entry, its header starting like an ASCII file
QByteArray binaryStl(int triangles, const QByteArray &header = "solid exported") {
  QByteArray contents = header.leftJustified(80, ' ', true);
  const quint32 count = triangles;
  contents.append(reinterpret_cast<const char *>(&count), 4);
  for (int i = 0; i < triangles; ++i) {
    const float values[12] = {0, 0, 1, 0, 0, float(i), 1, 0, float(i), 0, 1, float(i)};
    contents.append(reinterpret_cast<const char *>(values), sizeof(values));
    contents.append(2, '\0');
  }
  return contents;
}

// Like the real one: it reads constant/triSurface, writes <name>_patched.stl there,
// and writes nothing with no edge sharp enough, which a "smooth" STL stands for
const char *const kFakeSurfacePatch = R"SH(test "$1" = "-dict" && test -f "$2" || exit 3
echo "surfacePatch $(grep featureAngle "$2" | tr -s ' ' | sed 's,^ ,,')" >> ran
in=constant/triSurface/stlEditing.stl
test -f "$in" || exit 4
grep -q smooth "$in" && exit 0
grep -q failsplit "$in" && { echo '--> FOAM FATAL ERROR: (openfoam-2606)'; echo 'Cannot split.'; echo; echo '    From somewhere'; exit 1; }
echo 'For region a creating region a0'; echo 'For region a creating region a1'
if grep -q repeatedblocks "$in"; then
  printf 'solid a0\nendsolid a0\nsolid a1\nendsolid a1\nsolid a0\nendsolid a0\n' > constant/triSurface/stlEditing_patched.stl
elif grep -q lostparts "$in"; then
  printf 'solid a\nendsolid a\n' > constant/triSurface/stlEditing_patched.stl
else
  printf 'solid a0\nendsolid a0\nsolid a1\nendsolid a1\n' > constant/triSurface/stlEditing_patched.stl
fi
)SH";

// Like the real ones, each writes its triangle count before and after
const char *const kFakeSurfaceClean = R"SH(echo "surfaceClean $*" >> ran
test -f "$1" || exit 2
grep -q failclean "$1" && { echo '--> FOAM FATAL ERROR: (openfoam-2606)'; echo 'Cannot clean.'; echo; echo '    From somewhere'; exit 1; }
echo 'Triangles    : 12 in 2 region(s)'
if grep -q alreadyclean "$1"; then echo 'Triangles    : 12 in 2 region(s)'; cp "$1" "$4"
else echo 'Triangles    : 10 in 2 region(s)'; { cat "$1"; echo cleaned; } > "$4"; fi
)SH";

// Keeps every part of its input but a, or with "outsidebox" in it nothing
const char *const kFakeSurfaceSubset = R"SH(test -f "$1" && test -f "$2" || exit 2
echo "surfaceSubset $(grep -E 'zone|invertSelection' "$1" | tr -s ' ' | tr '\n' ' ')" >> ran
echo 'faces       : 4  (tri:4 quad:0 poly:0)'
if grep -q outsidebox "$2"; then echo 'faces       : 0  (tri:0 quad:0 poly:0)'; printf 'solid\nendsolid\n' > "$3"
else echo 'faces       : 2  (tri:2 quad:0 poly:0)'; awk '/^solid a/{skip=1} !skip{print} /^endsolid/{skip=0}' "$2" > "$3"; fi
)SH";

// Takes the place of MPI: runs the program once, and records how it was asked to
const char *const kFakeMpirun = R"SH(echo "mpirun $3" >> ran
shift 3
exec "$@"
)SH";

} // namespace

class MeshWorkflowTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_dir.isValid());
    // A dictionary saying "no blocks" makes a mesh of no cells, and exits 0, as a converter can
    m_install.addProgram("blockMesh", "test -f system/blockMeshDict && test -f system/controlDict || exit 3\n"
                                      "mkdir -p constant/polyMesh && touch constant/polyMesh/boundary\n"
                                      "grep -q 'no blocks' system/blockMeshDict && exit 0\n"
                                      "echo 'note \"nPoints:27  nCells:8  nFaces:36  nInternalFaces:12\";' > constant/polyMesh/owner\n");
    m_install.addProgram("checkMesh", QByteArray("cat <<'EOF'\n") + kCheckMeshOk + "EOF\n");
    m_install.addProgram("fluentMeshToFoam", kFakeFluentMeshToFoam);
    m_install.addProgram("ansysToFoam", kFakeAnsysToFoam);
    m_install.addProgram("splitMeshRegions", kFakeSplitMeshRegions);
    m_install.addProgram("surfaceCheck", kFakeSurfaceCheck);
    m_install.addProgram("surfaceFeatureExtract", "test -f system/surfaceFeatureExtractDict || exit 3\necho surfaceFeatureExtract >> ran\n");
    m_install.addProgram("snappyHexMesh", kFakeSnappyHexMesh);
    m_install.addProgram("surfaceTransformPoints", kFakeSurfaceTransformPoints);
    m_install.addProgram("surfaceConvert", kFakeSurfaceConvert);
    m_install.addProgram("surfacePatch", kFakeSurfacePatch);
    m_install.addProgram("surfaceClean", kFakeSurfaceClean);
    m_install.addProgram("surfaceSubset", kFakeSurfaceSubset);
    m_install.addProgram("decomposePar", kFakeDecomposePar);
    m_install.addProgram("reconstructParMesh", kFakeReconstructParMesh);
    m_install.addProgram("mpirun", kFakeMpirun);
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
  // An STL stored in the project, whose text the fake programs read
  void addStl(const QByteArray &contents = "solid", const QString &name = "part.stl",
              const QVariantList &bounds = boundsList(0, 1, 0, 1, 0, 1)) {
    const QString path = m_dir.filePath(name);
    writeFile(path, contents);
    ASSERT_TRUE(m_project.addGeometry(path));
    QVariantMap all{{QFileInfo(name).completeBaseName(), bounds}};
    m_workflow.setStlBounds(all);
  }
  QStringList ran() const {
    return QString::fromUtf8(readFile(m_project.caseDirectory() + "/ran")).split('\n', Qt::SkipEmptyParts);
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

  // No false alarm: the dictionary on disk is the one STORM wrote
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

TEST_F(MeshWorkflowTest, DictionaryNotWrittenByStormCountsAsEdited) {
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

// Binary meshes read several times faster; an older placeholder STORM wrote and nobody
// edited asks for them too, and follows the project's settings, while one the user
// edited stays as it is
TEST_F(MeshWorkflowTest, MeshesAreWrittenInBinary) {
  createProject();
  importStl();
  const QString controlDict = m_project.caseDirectory() + "/system/controlDict";
  // As meshing wrote it before it had write settings
  const QByteArray older = renderDefaultControlDict("simpleFoam");
  writeFile(controlDict, older);
  m_project.recordGeneratedFile("system/controlDict", contentHash(older));

  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(readFile(controlDict).contains("writeFormat     binary;"));
  EXPECT_TRUE(m_conflicts.isEmpty());

  // Changing the project's settings changes meshing's controlDict at the next mesh
  CaseSetup setup = m_project.caseModel().setup;
  setup.values.set("case/write/writeFormat", "ascii");
  m_project.setSetup(setup);
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(readFile(controlDict).contains("writeFormat     ascii;"));

  const QByteArray edited = older + "// mine\n";
  writeFile(controlDict, edited);
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(readFile(controlDict), edited);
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
  // Checked as part of generating, as a snappy mesh is
  EXPECT_TRUE(m_workflow.checkReport()["ok"].toBool());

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
  // blockMesh's owner, not the converter's empty one
  EXPECT_TRUE(readFile(polyMesh() + "/owner").contains("nCells:8"));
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

  m_workflow.cleanMesh();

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

TEST_F(MeshWorkflowTest, SnappyRunsEveryStepInOrderAndReportsTheMesh) {
  createProject();
  addStl();
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();

  EXPECT_EQ(ran(), (QStringList{"surfaceCheck", "surfaceFeatureExtract", "snappyHexMesh castellatedMesh snap"}));
  EXPECT_TRUE(QFile::exists(m_project.caseDirectory() + "/constant/triSurface/part.stl"));
  EXPECT_TRUE(m_workflow.meshWarnings().isEmpty());
  EXPECT_EQ(m_meshReady, QStringList{m_project.caseDirectory()});
  EXPECT_EQ(m_workflow.meshMethod(), QStringLiteral("snappyHexMesh"));
  EXPECT_FALSE(m_project.isModified());
  // The check is one of the steps
  EXPECT_TRUE(m_workflow.checkReport()["ok"].toBool());
  const QVariantMap surface = m_workflow.snappySurfaces()[0].toMap();
  EXPECT_EQ(surface["patch"].toString(), QStringLiteral("part"));
  EXPECT_TRUE(surface["report"].toMap()["closed"].toBool());
}

TEST_F(MeshWorkflowTest, ASuppressedStlIsLeftOutOfMeshingAndStaysSuppressed) {
  createProject();
  addStl("solid", "part.stl");
  addStl("solid", "spare.stl");
  m_workflow.setStlBounds({{"part", boundsList(0, 1, 0, 1, 0, 1)}, {"spare", boundsList(5, 6, 0, 1, 0, 1)}});
  ASSERT_EQ(m_workflow.snappySurfaces().size(), 2);

  int changed = 0;
  QObject::connect(&m_project, &ProjectManager::suppressionChanged, [&] { ++changed; });
  m_project.setSuppressed("spare", true);
  EXPECT_EQ(changed, 1);
  EXPECT_TRUE(m_project.isSuppressed("spare"));
  EXPECT_EQ(m_project.suppressed(), QStringList{"spare"});
  ASSERT_EQ(m_workflow.snappySurfaces().size(), 1);
  EXPECT_EQ(m_workflow.snappySurfaces()[0].toMap()["patch"].toString(), QStringLiteral("part"));
  // Still listed, and still in geometry/
  EXPECT_EQ(m_project.geometryFiles().size(), 2);

  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  const QByteArray dict = readFile(m_project.caseDirectory() + "/system/snappyHexMeshDict");
  EXPECT_TRUE(dict.contains("part.stl"));
  EXPECT_FALSE(dict.contains("spare"));
  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/constant/triSurface/spare.stl"));

  // Saved, followed by a rename, and kept on reopening
  ASSERT_TRUE(m_workflow.renameStl("spare", "extra"));
  EXPECT_EQ(m_project.suppressed(), QStringList{"extra"});
  const QJsonObject json = QJsonDocument::fromJson(readFile(m_project.filePath())).object();
  EXPECT_EQ(json["suppressed"].toArray(), QJsonArray{"extra"});
  ASSERT_TRUE(m_project.openProject(m_project.filePath()));
  EXPECT_TRUE(m_project.isSuppressed("extra"));

  // Every STL suppressed: nothing to mesh
  m_project.setSuppressed("part", true);
  EXPECT_FALSE(m_workflow.snappyBlockedReason().isEmpty());
  m_project.setSuppressed("part", false);
  m_project.setSuppressed("extra", false);
  EXPECT_TRUE(m_project.suppressed().isEmpty());
  EXPECT_EQ(m_workflow.snappySurfaces().size(), 2);
  // Removing it forgets it
  m_project.setSuppressed("extra", true);
  m_project.removeGeometry("extra");
  EXPECT_TRUE(m_project.suppressed().isEmpty());
}

TEST_F(MeshWorkflowTest, SnappyTellsTheViewToHideGeometryAndKeepsTheBlockToShow) {
  createProject();
  addStl();
  int finished = 0;
  int generated = 0;
  QObject::connect(&m_workflow, &MeshWorkflow::snappyFinished, [&] { ++finished; });
  QObject::connect(&m_workflow, &MeshWorkflow::meshGenerated, [&] { ++generated; });
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());

  EXPECT_EQ(finished, 1);
  // The block's copy and the snappy mesh each arrive as made
  EXPECT_GE(generated, 1);
  EXPECT_TRUE(m_workflow.hasSnappyMesh());
  const QVariantList views = m_workflow.meshViews();
  ASSERT_EQ(views.size(), 2);
  EXPECT_EQ(views[0].toMap()["id"].toString(), QStringLiteral("block"));
  EXPECT_EQ(views[1].toMap()["label"].toString(), QStringLiteral("Snappy"));
  EXPECT_EQ(m_workflow.shownMeshView(), QStringLiteral("current"));

  const QString copy = m_project.caseDirectory() + "/meshSteps/block";
  EXPECT_TRUE(QFile::exists(copy + "/constant/polyMesh/boundary"));
  EXPECT_TRUE(QFile::exists(copy + "/case.foam"));
  EXPECT_TRUE(QFile::exists(copy + "/system/controlDict"));

  m_meshReady.clear();
  generated = 0;
  m_workflow.showMeshView("block");
  EXPECT_EQ(m_meshReady, QStringList{copy});
  // Choosing a view to show makes nothing
  EXPECT_EQ(generated, 0);
  EXPECT_EQ(m_workflow.shownMeshView(), QStringLiteral("block"));
  m_workflow.showMeshView("castellated");
  EXPECT_EQ(m_meshReady.size(), 1);
}

TEST_F(MeshWorkflowTest, FailedSnappyLeavesABlockMeshNotCalledSnappy) {
  createProject();
  addStl("fatal");
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_FALSE(m_workflow.hasSnappyMesh());
  EXPECT_EQ(m_workflow.meshMethod(), QStringLiteral("blockMesh"));
  EXPECT_FALSE(m_project.isModified());
}

TEST_F(MeshWorkflowTest, DeletingAMeshRemovesEveryTraceOfItButNotTheSettings) {
  createProject();
  addStl();
  m_workflow.setSnappyValue("processors", 2);
  m_workflow.setSnappyOption("reconstruct", false);
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  m_meshCleared = 0;

  m_workflow.cleanMesh();

  EXPECT_FALSE(m_workflow.hasMesh());
  EXPECT_FALSE(m_workflow.hasSnappyMesh());
  EXPECT_FALSE(QDir(polyMesh()).exists());
  EXPECT_FALSE(QDir(m_project.caseDirectory() + "/processor0").exists());
  EXPECT_FALSE(QDir(m_project.caseDirectory() + "/meshSteps").exists());
  EXPECT_TRUE(m_workflow.meshViews().isEmpty());
  EXPECT_EQ(m_meshCleared, 1);
  EXPECT_EQ(m_workflow.snappy()["processors"].toInt(), 2);
  EXPECT_TRUE(QFile::exists(m_project.caseDirectory() + "/system/blockMeshDict"));
  EXPECT_EQ(m_project.geometryFiles().size(), 1);
  EXPECT_FALSE(m_project.isModified());
  EXPECT_FALSE(readFile(m_project.filePath()).contains("meshMethod"));
}

TEST_F(MeshWorkflowTest, DeletingABlockMeshAllowsGeneratingAgain) {
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  m_workflow.cleanMesh();
  EXPECT_FALSE(m_workflow.hasMesh());
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(m_workflow.hasMesh());
}

TEST_F(MeshWorkflowTest, ParallelSnappyDecomposesRunsReconstructsAndTidiesUp) {
  createProject();
  addStl();
  m_workflow.setSnappyValue("processors", 2);
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();

  EXPECT_EQ(ran(), (QStringList{"surfaceCheck", "surfaceFeatureExtract", "decomposePar", "mpirun 2",
                                "snappyHexMesh -parallel castellatedMesh snap", "reconstructParMesh"}));
  EXPECT_TRUE(readFile(m_project.caseDirectory() + "/system/decomposeParDict").contains("numberOfSubdomains 2;"));
  EXPECT_FALSE(m_workflow.meshDecomposed());
  EXPECT_FALSE(QDir(m_project.caseDirectory() + "/processor0").exists());
  EXPECT_TRUE(m_workflow.hasSnappyMesh());
  EXPECT_EQ(m_meshReady, QStringList{m_project.caseDirectory()});
  EXPECT_TRUE(m_workflow.checkReport()["ok"].toBool());
}

// Like renumberMesh -overwrite: the mesh where it is, serial or decomposed
const char *const kFakeRenumberMesh = "echo \"renumberMesh $*\" >> ran\n"
                                      "test -d constant/polyMesh || test -d processor0 || exit 1\n";

TEST_F(MeshWorkflowTest, RenumberingIsOffUntilAskedAndThenRunsBeforeTheCheck) {
  m_install.addProgram("renumberMesh", kFakeRenumberMesh);
  createProject();
  importStl();
  EXPECT_FALSE(m_workflow.renumberMesh());
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_FALSE(ran().join('\n').contains("renumberMesh"));

  // The view reads the mesh once it is renumbered, not while it is
  QStringList ranWhenShown;
  QObject::connect(&m_workflow, &MeshWorkflow::meshReady, [&] { ranWhenShown = ran(); });
  m_workflow.setRenumberMesh(true);
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran(), QStringList{"renumberMesh -overwrite -no-fields"});
  EXPECT_EQ(ranWhenShown, QStringList{"renumberMesh -overwrite -no-fields"});
  EXPECT_TRUE(m_workflow.checkReport()["ok"].toBool());

  // Kept with the project
  ASSERT_TRUE(m_project.saveProject());
  EXPECT_TRUE(readFile(m_project.filePath()).contains("\"renumberMesh\": true"));
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  EXPECT_TRUE(reopened.caseModel().renumberMesh);
}

TEST_F(MeshWorkflowTest, ADecomposedMeshIsRenumberedInParallel) {
  m_install.addProgram("renumberMesh", kFakeRenumberMesh);
  createProject();
  addStl();
  m_workflow.setRenumberMesh(true);
  m_workflow.setSnappyValue("processors", 2);
  m_workflow.setSnappyOption("reconstruct", false);
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  // checkMesh -parallel goes through mpirun too
  EXPECT_EQ(ran().mid(ran().size() - 3), (QStringList{"mpirun 2", "renumberMesh -overwrite -no-fields -parallel", "mpirun 2"}));

  // And on request, with as many processes as the case has
  m_workflow.renumberCurrentMesh();
  ASSERT_TRUE(waitForJob());
  // checkMesh -parallel goes through mpirun too
  EXPECT_EQ(ran().mid(ran().size() - 3), (QStringList{"mpirun 2", "renumberMesh -overwrite -no-fields -parallel", "mpirun 2"}));
}

TEST_F(MeshWorkflowTest, AnImportedMeshCanBeRenumbered) {
  m_install.addProgram("renumberMesh", kFakeRenumberMesh);
  createProject();
  m_workflow.renumberCurrentMesh();
  EXPECT_EQ(m_errors.size(), 1);
  m_errors.clear();

  m_workflow.importFluentMesh(fluentFile(), 1);
  ASSERT_TRUE(waitForJob());
  m_workflow.renumberCurrentMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran(), QStringList{"renumberMesh -overwrite -no-fields"});
  EXPECT_FALSE(m_workflow.importedMesh().isEmpty());
}

TEST_F(MeshWorkflowTest, RenumberingLeavesTheFieldsAsEachForkSays) {
  m_install.addProgram("renumberMesh", kFakeRenumberMesh);
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  // The Foundation's spelling, and none in v2306, which renumbers the fields too
  for (const auto &[version, expected] : std::vector<std::pair<QByteArray, QString>>{
           {"12", "renumberMesh -overwrite -noFields"}, {"v2306", "renumberMesh -overwrite"}}) {
    FakeFoamInstall release(version);
    m_workflow.setInstallation(release.bashrc());
    m_workflow.renumberCurrentMesh();
    ASSERT_TRUE(waitForJob());
    ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
    EXPECT_EQ(ran().last(), expected);
  }
}

TEST_F(MeshWorkflowTest, AMeshWithResultsIsNotRenumbered) {
  m_install.addProgram("renumberMesh", kFakeRenumberMesh);
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(QDir(m_project.caseDirectory()).mkpath("0.5"));

  m_workflow.renumberCurrentMesh();
  EXPECT_FALSE(m_workflow.isBusy());
  ASSERT_EQ(m_errors.size(), 1);
  EXPECT_TRUE(m_errors[0].contains("results"));
  EXPECT_TRUE(ran().isEmpty());
}

TEST_F(MeshWorkflowTest, ParallelMeshCanStayDecomposedAndBeReconstructedLater) {
  createProject();
  addStl();
  m_workflow.setSnappyValue("processors", 2);
  m_workflow.setSnappyOption("reconstruct", false);
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();

  // The block must not pass for the mesh
  EXPECT_FALSE(QDir(polyMesh()).exists());
  EXPECT_TRUE(m_workflow.meshDecomposed());
  EXPECT_TRUE(m_workflow.hasMesh());
  EXPECT_TRUE(m_workflow.hasSnappyMesh());
  EXPECT_TRUE(m_workflow.meshWarnings().isEmpty());
  // Checked on the processor directories too: the fake mpirun records each run
  EXPECT_EQ(ran().count("mpirun 2"), 2);
  EXPECT_FALSE(ran().contains("reconstructParMesh"));
  m_workflow.checkMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(ran().count("mpirun 2"), 3);

  m_meshReady.clear();
  m_workflow.reconstructMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_FALSE(m_workflow.meshDecomposed());
  EXPECT_TRUE(QFile::exists(polyMesh() + "/boundary"));
  EXPECT_FALSE(QDir(m_project.caseDirectory() + "/processor0").exists());
  EXPECT_EQ(m_meshReady, QStringList{m_project.caseDirectory()});
}

TEST_F(MeshWorkflowTest, DecomposedMeshMissingTheSurfaceIsStillReported) {
  createProject();
  addStl("missed");
  m_workflow.setSnappyValue("processors", 2);
  m_workflow.setSnappyOption("reconstruct", false);
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_EQ(m_workflow.meshWarnings().size(), 1);
  EXPECT_TRUE(m_workflow.meshWarnings()[0].contains("no faces"));
}

TEST_F(MeshWorkflowTest, SeparateStepsRunInOrderEachFromTheLastOnesMesh) {
  createProject();
  addStl();
  m_workflow.setSnappyOption("addLayers", true);
  const auto step = [&](const QString &id) {
    for (const QVariant &value : m_workflow.snappySteps())
      if (value.toMap()["id"].toString() == id)
        return value.toMap();
    return QVariantMap{};
  };
  EXPECT_TRUE(step("block")["available"].toBool());
  EXPECT_FALSE(step("castellated")["available"].toBool());

  // Nothing to start from yet
  m_workflow.runSnappyStep("snapped");
  ASSERT_EQ(m_errors.size(), 1);
  m_errors.clear();

  m_workflow.runSnappyStep("block");
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(ran(), (QStringList{"surfaceCheck"}));
  EXPECT_EQ(m_workflow.shownMeshView(), QStringLiteral("block"));
  EXPECT_FALSE(m_workflow.hasSnappyMesh());
  EXPECT_TRUE(step("block")["done"].toBool());
  EXPECT_TRUE(step("castellated")["available"].toBool());

  for (const char *id : {"castellated", "snapped", "layers"}) {
    m_workflow.runSnappyStep(id);
    ASSERT_TRUE(waitForJob());
    ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
    EXPECT_EQ(m_workflow.shownMeshView(), QString::fromLatin1(id));
    EXPECT_TRUE(QFile::exists(m_project.caseDirectory() + "/meshSteps/" + id + "/constant/polyMesh/boundary"));
  }
  EXPECT_EQ(ran().mid(1), (QStringList{"surfaceFeatureExtract", "snappyHexMesh castellatedMesh", "surfaceFeatureExtract", "snappyHexMesh snap",
                                       "surfaceFeatureExtract", "snappyHexMesh addLayers"}));
  EXPECT_TRUE(m_workflow.hasSnappyMesh());

  // Each started from the one before, and the copies show how far each had got
  EXPECT_EQ(QString::fromLatin1(readFile(m_project.caseDirectory() + "/meshSteps/snapped/constant/polyMesh/stages")).split('\n', Qt::SkipEmptyParts).size(), 2);
  EXPECT_EQ(QString::fromLatin1(readFile(polyMesh() + "/stages")).split('\n', Qt::SkipEmptyParts).size(), 3);

  // The case's mesh is the last step's, so it is not offered twice
  QStringList views;
  for (const QVariant &view : m_workflow.meshViews())
    views << view.toMap()["id"].toString();
  EXPECT_EQ(views, (QStringList{"block", "castellated", "snapped", "layers"}));

  // Repeating a step starts from the step before and drops what came after
  m_workflow.runSnappyStep("snapped");
  ASSERT_TRUE(waitForJob());
  EXPECT_FALSE(QDir(m_project.caseDirectory() + "/meshSteps/layers").exists());
  EXPECT_EQ(QString::fromLatin1(readFile(polyMesh() + "/stages")).split('\n', Qt::SkipEmptyParts).size(), 2);

  int finished = 0;
  QObject::connect(&m_workflow, &MeshWorkflow::snappyFinished, [&] { ++finished; });
  m_meshReady.clear();
  m_workflow.mergeSnappySteps();
  ASSERT_TRUE(waitForJob());
  EXPECT_FALSE(m_workflow.canMergeSteps());
  EXPECT_EQ(finished, 1);
  EXPECT_EQ(m_meshReady, QStringList{m_project.caseDirectory()});
  EXPECT_TRUE(m_workflow.checkReport()["ok"].toBool());
  views.clear();
  for (const QVariant &view : m_workflow.meshViews())
    views << view.toMap()["id"].toString();
  EXPECT_EQ(views, (QStringList{"block", "current"}));
  EXPECT_FALSE(QDir(m_project.caseDirectory() + "/meshSteps/castellated").exists());
}

TEST_F(MeshWorkflowTest, SeparateStepsInParallelEachReconstruct) {
  createProject();
  addStl();
  m_workflow.setSnappyValue("processors", 2);
  m_workflow.setSnappyOption("reconstruct", false);
  m_workflow.runSnappyStep("block");
  ASSERT_TRUE(waitForJob());
  m_workflow.runSnappyStep("castellated");
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran().mid(2), (QStringList{"decomposePar", "mpirun 2", "snappyHexMesh -parallel castellatedMesh", "reconstructParMesh"}));
  EXPECT_TRUE(QFile::exists(m_project.caseDirectory() + "/meshSteps/castellated/constant/polyMesh/boundary"));
  EXPECT_FALSE(m_workflow.meshDecomposed());
}

TEST_F(MeshWorkflowTest, ReopeningKeepsTheParallelAndStepOptions) {
  createProject();
  addStl();
  m_workflow.setSnappyValue("processors", 4);
  m_workflow.setSnappyOption("reconstruct", false);
  m_workflow.setSnappyOption("separateSteps", true);
  m_workflow.runSnappyStep("block");
  ASSERT_TRUE(waitForJob());
  const QString file = m_project.filePath();
  ASSERT_TRUE(m_project.saveProject());
  ASSERT_TRUE(m_project.openProject(file));
  EXPECT_EQ(m_workflow.snappy()["processors"].toInt(), 4);
  EXPECT_FALSE(m_workflow.snappy()["reconstruct"].toBool());
  EXPECT_TRUE(m_workflow.snappy()["separateSteps"].toBool());
  EXPECT_EQ(m_workflow.meshViews()[0].toMap()["id"].toString(), QStringLiteral("block"));
}

TEST_F(MeshWorkflowTest, TooFewProcessesBlockSnappy) {
  createProject();
  addStl();
  m_workflow.setSnappyValue("processors", 0);
  EXPECT_FALSE(m_workflow.snappyBlockedReason().isEmpty());
}

TEST_F(MeshWorkflowTest, EditingAnStlReplacesTheProjectsCopyOnlyAndAsksForTheRightTransform) {
  createProject();
  addStl("solid", "my part.stl");
  QStringList edited;
  QObject::connect(&m_workflow, &MeshWorkflow::stlEdited, [&](const QString &path) { edited << path; });
  const QString copy = m_dir.filePath("box/geometry/my part.stl");

  m_workflow.scaleStl("my part", 0.001, 0.001, 0.002);
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran().last(), QStringLiteral("surfaceTransformPoints -write-scale (0.001 0.001 0.002) stlEditing.in.stl stlEditing.out.stl"));
  EXPECT_EQ(edited, QStringList{copy});
  EXPECT_TRUE(readFile(copy).contains("transformed"));
  EXPECT_EQ(readFile(m_dir.filePath("my part.stl")), QByteArray("solid"));
  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/stlEditing.in.stl"));
  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/stlEditing.out.stl"));
  EXPECT_FALSE(QFile::exists(copy + ".previous"));

  m_workflow.translateStl("my part", 1, -2, 0.5);
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(ran().last(), QStringLiteral("surfaceTransformPoints -translate (1 -2 0.5) stlEditing.in.stl stlEditing.out.stl"));
  m_workflow.rotateStl("my part", 2, 90, false);
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(ran().last(), QStringLiteral("surfaceTransformPoints -rotate-z 90 -auto-centre stlEditing.in.stl stlEditing.out.stl"));
  m_workflow.rotateStl("my part", 0, -45, true);
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(ran().last(), QStringLiteral("surfaceTransformPoints -rotate-x -45 stlEditing.in.stl stlEditing.out.stl"));
  EXPECT_EQ(edited.size(), 4);
}

TEST_F(MeshWorkflowTest, EditsThatChangeNothingOrAreInvalidRunNothing) {
  createProject();
  addStl();
  m_workflow.scaleStl("part", 1, 1, 1);
  m_workflow.translateStl("part", 0, 0, 0);
  m_workflow.rotateStl("part", 1, 0, false);
  EXPECT_TRUE(ran().isEmpty());
  EXPECT_TRUE(m_errors.isEmpty());

  m_workflow.scaleStl("part", -1, 1, 1);
  m_workflow.scaleStl("part", 0, 1, 1);
  m_workflow.translateStl("part", std::nan(""), 0, 0);
  m_workflow.rotateStl("part", 3, 10, false);
  m_workflow.scaleStl("nothing", 2, 2, 2);
  EXPECT_EQ(m_errors.size(), 5);
  EXPECT_TRUE(ran().isEmpty());
}

TEST_F(MeshWorkflowTest, FailedOrEmptyTransformLeavesTheStlAlone) {
  createProject();
  addStl("failtransform");
  const QString copy = m_project.geometryFiles().first();
  QStringList edited;
  QObject::connect(&m_workflow, &MeshWorkflow::stlEdited, [&](const QString &path) { edited << path; });
  m_workflow.scaleStl("part", 2, 2, 2);
  ASSERT_TRUE(waitForJob());
  ASSERT_EQ(m_errors.size(), 1);
  EXPECT_TRUE(m_errors[0].contains("Cannot transform.")) << m_errors[0].toStdString();
  EXPECT_EQ(readFile(copy), QByteArray("failtransform"));

  m_errors.clear();
  writeFile(copy, "writesnothing");
  m_workflow.scaleStl("part", 2, 2, 2);
  ASSERT_TRUE(waitForJob());
  ASSERT_EQ(m_errors.size(), 1);
  EXPECT_EQ(readFile(copy), QByteArray("writesnothing"));
  EXPECT_TRUE(edited.isEmpty());
}

TEST_F(MeshWorkflowTest, SplittingAnStlReplacesItAndNamesTheParts) {
  createProject();
  addStl("solid", "my part.stl");
  QStringList solids{"none yet"}, edited;
  QObject::connect(&m_workflow, &MeshWorkflow::stlSplit, [&](const QString &, const QStringList &list) { solids = list; });
  QObject::connect(&m_workflow, &MeshWorkflow::stlEdited, [&](const QString &path) { edited << path; });
  writeFile(m_project.caseDirectory() + "/keep", "x");
  QDir(m_project.caseDirectory()).mkpath("system");
  writeFile(m_project.caseDirectory() + "/system/surfacePatchDict", "the user's own");

  m_workflow.splitStl("my part", 42.5);
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran().last(), QStringLiteral("surfacePatch featureAngle 42.5;"));
  EXPECT_EQ(solids, (QStringList{"a0", "a1"}));
  EXPECT_EQ(edited.size(), 1);
  EXPECT_TRUE(readFile(m_project.geometryFiles().first()).contains("solid a1"));
  // Nothing of the job stays in the case, and the user's dictionary is not touched
  const QString caseDir = m_project.caseDirectory();
  EXPECT_FALSE(QFile::exists(caseDir + "/constant/triSurface/stlEditing.stl"));
  EXPECT_FALSE(QFile::exists(caseDir + "/constant/triSurface/stlEditing_patched.stl"));
  EXPECT_FALSE(QFile::exists(caseDir + "/system/stlEditingSurfacePatchDict"));
  EXPECT_EQ(readFile(caseDir + "/system/surfacePatchDict"), QByteArray("the user's own"));
}

TEST_F(MeshWorkflowTest, SplitWithNoSharpEdgeIsReportedAndChangesNothing) {
  createProject();
  addStl("smooth");
  QStringList solids{"none yet"}, edited;
  QObject::connect(&m_workflow, &MeshWorkflow::stlSplit, [&](const QString &, const QStringList &list) { solids = list; });
  QObject::connect(&m_workflow, &MeshWorkflow::stlEdited, [&](const QString &path) { edited << path; });
  m_workflow.splitStl("part", 30);
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_TRUE(solids.isEmpty());
  EXPECT_TRUE(edited.isEmpty());
  EXPECT_EQ(readFile(m_project.geometryFiles().first()), QByteArray("smooth"));
}

TEST_F(MeshWorkflowTest, SplitCountsPartsNotTheBlocksOneMayBeWrittenIn) {
  createProject();
  addStl("repeatedblocks");
  QStringList solids;
  QObject::connect(&m_workflow, &MeshWorkflow::stlSplit, [&](const QString &, const QStringList &list) { solids = list; });
  m_workflow.splitStl("part", 30);
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(solids, (QStringList{"a0", "a1"}));
  EXPECT_TRUE(readFile(m_project.geometryFiles().first()).contains("solid a1"));
}

// Every triangle is in what it wrote, so that is used, with the parts it merged
TEST_F(MeshWorkflowTest, SplitThatMergesThePartsItReportedStillReplacesTheStl) {
  createProject();
  addStl("lostparts");
  QStringList split;
  QObject::connect(&m_workflow, &MeshWorkflow::stlSplit, [&split](const QString &, const QStringList &solids) { split = solids; });
  m_workflow.splitStl("part", 30);
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(split, QStringList{"a"});
  EXPECT_EQ(readFile(m_project.geometryFiles().first()), QByteArray("solid a\nendsolid a\n"));
}

TEST_F(MeshWorkflowTest, FailedOrInvalidSplitLeavesTheStlAlone) {
  createProject();
  addStl("failsplit");
  for (const double angle : {0.0, -5.0, 180.0, std::nan("")})
    m_workflow.splitStl("part", angle);
  EXPECT_EQ(m_errors.size(), 4);
  EXPECT_TRUE(ran().isEmpty());
  m_errors.clear();

  m_workflow.splitStl("part", 30);
  ASSERT_TRUE(waitForJob());
  ASSERT_EQ(m_errors.size(), 1);
  EXPECT_TRUE(m_errors[0].contains("Cannot split.")) << m_errors[0].toStdString();
  EXPECT_EQ(readFile(m_project.geometryFiles().first()), QByteArray("failsplit"));
  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/system/stlEditingSurfacePatchDict"));

  m_errors.clear();
  m_workflow.splitStl("no such", 30);
  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/system/stlEditingSurfacePatchDict"));
}

namespace {
QByteArray solid(const QByteArray &name, const QByteArray &vertex) {
  return "solid " + name + "\n facet normal 0 0 1\n  outer loop\n   vertex " + vertex + "\n   vertex 1 0 0\n   vertex 0 1 0\n  endloop\n endfacet\nendsolid " + name + "\n";
}
const QByteArray kPartedStl = solid("a", "0 0 1") + solid("b", "0 0 2") + solid("c", "0 0 3") + solid("a", "0 0 4");
}

struct Repair {
  QString tool;
  int before = -1;
  int after = -1;
};

TEST_F(MeshWorkflowTest, AnExampleIsMeshedFromItsOwnBlockMeshDict) {
  m_project.setExamplesRoot(QStringLiteral(STORM_EXAMPLES_DIR));
  ASSERT_TRUE(m_project.newProjectFromExample(m_dir.path(), "vortexShed"));
  const QString dict = m_project.caseDirectory() + "/system/blockMeshDict";
  const QByteArray before = readFile(dict);
  ASSERT_TRUE(m_workflow.isBusy());
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  // The tutorial's dictionary, not one of STORM's, imported where it is: no STL needed
  EXPECT_EQ(readFile(dict), before);
  EXPECT_TRUE(m_workflow.hasMesh());
  EXPECT_EQ(m_project.caseModel().importedMesh.format, "blockMesh");
  EXPECT_EQ(m_project.caseModel().importedMesh.file, "blockMeshDict");
  EXPECT_FALSE(m_project.caseModel().generatedFiles.contains("system/blockMeshDict"));
  EXPECT_TRUE(m_workflow.checkReport()["complete"].toBool());
  EXPECT_EQ(m_meshReady.size(), 1);
  // blockMesh read STORM's placeholder controlDict, which the solver's case replaces
  EXPECT_TRUE(m_project.caseModel().generatedFiles.contains("system/controlDict"));
}

// Import Mesh's blockMeshDict: copied over the case's (STORM's, which it then no longer is)
// and run by blockMesh; one that makes no cells leaves the mesh and the dictionary as they
// were; undone, the dictionary before comes back
TEST_F(MeshWorkflowTest, ABlockMeshDictIsImportedIntoTheCase) {
  createProject();
  importStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  const QByteArray storms = readFile(dictPath());
  ASSERT_TRUE(m_project.caseModel().generatedFiles.contains("system/blockMeshDict"));

  const QString broken = m_dir.filePath("broken/blockMeshDict");
  QDir().mkpath(QFileInfo(broken).path());
  writeFile(broken, "FoamFile {} // no blocks\n");
  m_workflow.importMesh("blockMesh", broken, 1);
  ASSERT_TRUE(waitForJob());
  ASSERT_EQ(m_errors.size(), 1);
  EXPECT_EQ(readFile(dictPath()), storms);
  EXPECT_TRUE(m_project.caseModel().generatedFiles.contains("system/blockMeshDict"));
  EXPECT_TRUE(m_project.caseModel().importedMesh.file.isEmpty());
  m_errors.clear();

  const QString mine = m_dir.filePath("mine/blockMeshDict");
  QDir().mkpath(QFileInfo(mine).path());
  writeFile(mine, "FoamFile {} // the user's blocks\n");
  m_workflow.importMesh("blockMesh", mine, 1);
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(readFile(dictPath()), QByteArray("FoamFile {} // the user's blocks\n"));
  EXPECT_FALSE(m_project.caseModel().generatedFiles.contains("system/blockMeshDict"));
  EXPECT_EQ(m_project.caseModel().importedMesh.format, "blockMesh");
  EXPECT_EQ(m_project.caseModel().importedMesh.file, "blockMeshDict");
  EXPECT_TRUE(m_workflow.hasMesh());
}

// The flange: the tutorial's ANSYS file in its case, converted in millimetres by Import
// Mesh and checked, so the example is ready to run
TEST_F(MeshWorkflowTest, AnExampleWithAMeshFileIsImportedAndChecked) {
  m_project.setExamplesRoot(QStringLiteral(STORM_EXAMPLES_DIR));
  ASSERT_TRUE(m_project.newProjectFromExample(m_dir.path(), "flange"));
  ASSERT_TRUE(m_workflow.isBusy()) << m_errors.join('\n').toStdString();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran(), QStringList{"ansysToFoam -scale 0.001 flange.ans"});
  EXPECT_TRUE(m_workflow.hasMesh());
  EXPECT_EQ(m_project.caseModel().importedMesh.format, "ansys");
  EXPECT_EQ(m_project.caseModel().importedMesh.file, "flange.ans");
  EXPECT_TRUE(m_workflow.checkReport()["complete"].toBool());
  EXPECT_EQ(m_meshReady.size(), 1);
  // The converter's patch1 to patch4, named after what they are
  const QByteArray boundary = readFile(m_project.caseDirectory() + "/constant/polyMesh/boundary");
  for (const char *patch : {"outerSurface", "mountingFace", "boltSeats", "bore"})
    EXPECT_TRUE(boundary.contains(QByteArray("    ") + patch + "\n    {")) << patch;
  EXPECT_FALSE(boundary.contains("patch"  "1")) << boundary.toStdString();
  EXPECT_EQ(m_workflow.meshPatchNames(), (QStringList{"boltSeats", "bore", "mountingFace", "outerSurface"}));
}

// The valve: STORM's snappyHexMesh from its settings, once the view has read its STL
TEST_F(MeshWorkflowTest, AnExampleWithAnStlIsMeshedOnceTheStlIsRead) {
  m_project.setExamplesRoot(QStringLiteral(STORM_EXAMPLES_DIR));
  ASSERT_TRUE(m_project.newProjectFromExample(m_dir.path(), "valve"));
  EXPECT_FALSE(m_workflow.isBusy());
  EXPECT_TRUE(m_workflow.exampleMeshWaiting());
  // The view reports the STL's bounds: the example's own domain stays
  const BlockMeshSettings domain = m_project.caseModel().blockMesh;
  m_workflow.setStlBounds({{"valve", boundsList(-0.424, 0.2716, 0, 0.081, -0.19975, 0)}});
  EXPECT_FALSE(m_workflow.exampleMeshWaiting());
  ASSERT_TRUE(m_workflow.isBusy()) << m_errors.join('\n').toStdString();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(m_project.caseModel().blockMesh.max, domain.max);
  EXPECT_EQ(m_project.caseModel().blockMesh.cells, domain.cells);
  EXPECT_EQ(ran(), (QStringList{"surfaceCheck", "surfaceFeatureExtract", "decomposePar", "mpirun 4",
                                "snappyHexMesh -parallel castellatedMesh snap addLayers", "reconstructParMesh"}));
  EXPECT_TRUE(m_workflow.hasSnappyMesh());
  // Its patches, the walls finer and with layers
  const QByteArray dict = readFile(m_project.caseDirectory() + "/system/snappyHexMeshDict");
  for (const char *patch : {"inlet", "outlet", "symmetry", "walls"})
    EXPECT_TRUE(dict.contains(QByteArray(patch) + " { name " + patch + "; }")) << patch;
  EXPECT_TRUE(dict.contains("walls { nSurfaceLayers 3; }")) << dict.toStdString();
  EXPECT_TRUE(m_workflow.checkReport()["ok"].toBool());

  // Opening another project ends a wait
  ASSERT_TRUE(m_project.newProjectFromExample(m_dir.path(), "valve"));
  EXPECT_TRUE(m_workflow.exampleMeshWaiting());
  createProject();
  EXPECT_FALSE(m_workflow.exampleMeshWaiting());
}

TEST_F(MeshWorkflowTest, CleaningAnStlReplacesItAndReportsTheTriangles) {
  createProject();
  addStl("solid", "my part.stl");
  Repair repair;
  QStringList edited;
  QObject::connect(&m_workflow, &MeshWorkflow::stlRepaired, [&](const QString &, const QString &tool, int before, int after) {
    repair = {tool, before, after};
  });
  QObject::connect(&m_workflow, &MeshWorkflow::stlEdited, [&](const QString &path) { edited << path; });

  m_workflow.cleanStl("my part", 1e-5, 0.1);
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran().last(), QStringLiteral("surfaceClean stlEditing.in.stl 1e-05 0.1 stlEditing.out.stl"));
  EXPECT_EQ(repair.tool, "clean");
  EXPECT_EQ(repair.before, 12);
  EXPECT_EQ(repair.after, 10);
  EXPECT_EQ(edited.size(), 1);
  EXPECT_TRUE(readFile(m_project.geometryFiles().first()).contains("cleaned"));
  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/stlEditing.in.stl"));
  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/stlEditing.out.stl"));
}

TEST_F(MeshWorkflowTest, CleanThatRemovesNothingLeavesTheFileAlone) {
  createProject();
  addStl("alreadyclean");
  Repair repair;
  QStringList edited;
  QObject::connect(&m_workflow, &MeshWorkflow::stlRepaired, [&](const QString &, const QString &tool, int before, int after) {
    repair = {tool, before, after};
  });
  QObject::connect(&m_workflow, &MeshWorkflow::stlEdited, [&](const QString &path) { edited << path; });
  m_workflow.cleanStl("part", 0, 0);
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(repair.before, 12);
  EXPECT_EQ(repair.after, 12);
  EXPECT_TRUE(edited.isEmpty());
  EXPECT_EQ(readFile(m_project.geometryFiles().first()), QByteArray("alreadyclean"));
}

TEST_F(MeshWorkflowTest, FailedOrInvalidCleanLeavesTheStlAlone) {
  createProject();
  addStl("failclean");
  m_workflow.cleanStl("part", -1, 0.1);
  m_workflow.cleanStl("part", 0.1, 1.5);
  m_workflow.cleanStl("part", std::nan(""), 0.1);
  EXPECT_EQ(m_errors.size(), 3);
  EXPECT_TRUE(ran().isEmpty());
  m_errors.clear();

  m_workflow.cleanStl("part", 0.001, 0.1);
  ASSERT_TRUE(waitForJob());
  ASSERT_EQ(m_errors.size(), 1);
  EXPECT_TRUE(m_errors[0].contains("Cannot clean.")) << m_errors[0].toStdString();
  EXPECT_EQ(readFile(m_project.geometryFiles().first()), QByteArray("failclean"));
}

// A suppressed STL is not meshed, so another may take its patch names; unsuppressed, the
// clash stops generation rather than merging the two patches
TEST_F(MeshWorkflowTest, ASuppressedStlsPatchNamesAreFreeButAClashBlocksMeshing) {
  createProject();
  addStl(kPartedStl, "whole.stl");
  addStl(kPartedStl, "half.stl");
  m_workflow.setStlBounds({{"whole", boundsList(0, 1, 0, 1, 0, 1)}, {"half", boundsList(0, 1, 0, 1, 0, 1)}});
  ASSERT_TRUE(m_workflow.createStlPatch("whole", "inlet", {"a"}));
  EXPECT_FALSE(m_workflow.createStlPatch("half", "inlet", {"a"}));
  m_project.setSuppressed("whole", true);
  m_errors.clear();
  ASSERT_TRUE(m_workflow.createStlPatch("half", "inlet", {"a"})) << m_errors.join('\n').toStdString();
  EXPECT_FALSE(m_workflow.snappyBlockedReason().contains("both have a patch named"));
  m_project.setSuppressed("whole", false);
  EXPECT_TRUE(m_workflow.snappyBlockedReason().contains("both have a patch named inlet")) << m_workflow.snappyBlockedReason().toStdString();
}

TEST_F(MeshWorkflowTest, SubsetKeepsWhatIsInTheBoxAndDropsLostPartsFromPatches) {
  createProject();
  addStl(kPartedStl);
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"a"}));
  ASSERT_TRUE(m_workflow.createStlPatch("part", "outlet", {"b"}));
  Repair repair;
  QObject::connect(&m_workflow, &MeshWorkflow::stlRepaired, [&](const QString &, const QString &tool, int before, int after) {
    repair = {tool, before, after};
  });

  m_workflow.subsetStl("part", {0, -1, 0.5}, {1, 2, 3}, false);
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran().last(), QStringLiteral("surfaceSubset zone ( (0 -1 0.5) (1 2 3) ); invertSelection true; "));
  EXPECT_EQ(repair.tool, "subset");
  EXPECT_EQ(repair.before, 4);
  EXPECT_EQ(repair.after, 2);
  EXPECT_EQ(stlPartNames(m_project.geometryFiles().first()), (QStringList{"b", "c"}));
  // Part a went, and the patch made of it with it; c stays in the rest
  QStringList names;
  for (const QVariant &patch : m_workflow.stlPatches())
    names << patch.toMap()["name"].toString();
  EXPECT_EQ(names, (QStringList{"outlet", "part_rest"}));
  EXPECT_EQ(stlBlockNames(m_project.caseDirectory() + "/constant/triSurface/part.stl"), (QStringList{"outlet", "part_rest"}));
  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/system/stlEditingSurfaceSubsetDict"));
}

TEST_F(MeshWorkflowTest, SubsetThatRemovesEverythingOrHasNoBoxChangesNothing) {
  createProject();
  addStl("outsidebox");
  m_workflow.subsetStl("part", {0, 0, 0}, {1, 1}, true);
  m_workflow.subsetStl("part", {0, 0, 2}, {1, 1, 1}, true);
  m_workflow.subsetStl("part", {0, 0, "x"}, {1, 1, 1}, true);
  EXPECT_EQ(m_errors.size(), 3);
  EXPECT_TRUE(ran().isEmpty());
  m_errors.clear();

  m_workflow.subsetStl("part", {0, 0, 0}, {1, 1, 1}, true);
  ASSERT_TRUE(waitForJob());
  ASSERT_EQ(m_errors.size(), 1);
  EXPECT_TRUE(m_errors[0].contains("every triangle")) << m_errors[0].toStdString();
  EXPECT_TRUE(ran().last().contains("invertSelection false;")) << ran().last().toStdString();
  EXPECT_EQ(readFile(m_project.geometryFiles().first()), QByteArray("outsidebox"));
}

TEST(StlFileTest, EmptySolidsAreRemovedAndTheRestKeptAsTheyAre) {
  QTemporaryDir dir;
  const QString path = dir.filePath("s.stl");
  QString error;
  writeFile(path, solid("a", "0 0 1") + "solid gone\nendsolid gone\n" + solid("b", "0 0 2"));
  ASSERT_TRUE(removeEmptyStlSolids(path, &error)) << error.toStdString();
  EXPECT_EQ(readFile(path), solid("a", "0 0 1") + solid("b", "0 0 2"));
  ASSERT_TRUE(removeEmptyStlSolids(path, &error));
  EXPECT_EQ(readFile(path), solid("a", "0 0 1") + solid("b", "0 0 2"));
  EXPECT_FALSE(removeEmptyStlSolids(dir.filePath("missing.stl"), &error));
}

TEST(StlFileTest, PartsAreNamesNotBlocks) {
  QTemporaryDir dir;
  const QString path = dir.filePath("s.stl");
  writeFile(path, kPartedStl);
  EXPECT_EQ(stlBlockNames(path), (QStringList{"a", "b", "c", "a"}));
  EXPECT_EQ(stlPartNames(path), (QStringList{"a", "b", "c"}));
  writeFile(path, "solid\nendsolid\n");
  EXPECT_EQ(stlPartNames(path), QStringList{kUnnamedStlPart});
}

TEST(StlFileTest, CombiningKeepsEveryTriangleAndLeavesTheRestAsParts) {
  QTemporaryDir dir;
  const QString path = dir.filePath("s.stl"), target = dir.filePath("t.stl");
  writeFile(path, kPartedStl);
  StlPatch patch;
  patch.name = "inlet";
  patch.parts = QStringList{"a", "c"};
  QString error;
  ASSERT_TRUE(writeStlWithPatches(path, target, {patch}, &error)) << error.toStdString();
  EXPECT_EQ(stlBlockNames(target), (QStringList{"inlet", "b"}));
  const QByteArray written = readFile(target);
  for (const QByteArray vertex : {"vertex 0 0 1", "vertex 0 0 2", "vertex 0 0 3", "vertex 0 0 4"})
    EXPECT_EQ(written.count(vertex), 1) << vertex.constData();
  EXPECT_LT(written.indexOf("vertex 0 0 4"), written.indexOf("solid b"));
}

TEST(StlFileTest, ABinaryStlIsToldByItsSizeNotItsHeader) {
  QTemporaryDir dir;
  const QString binary = dir.filePath("b.stl"), ascii = dir.filePath("a.stl"), cut = dir.filePath("c.stl");
  writeFile(binary, binaryStl(3));
  writeFile(ascii, kPartedStl);
  writeFile(cut, binaryStl(3).chopped(10));
  EXPECT_TRUE(isBinaryStl(binary));
  EXPECT_FALSE(isBinaryStl(ascii));
  EXPECT_FALSE(isBinaryStl(cut));
  EXPECT_FALSE(isBinaryStl(dir.filePath("missing.stl")));
}

TEST(StlFileTest, ABinaryStlIsOnePartAndCombinesToAscii) {
  QTemporaryDir dir;
  const QString path = dir.filePath("s.stl"), target = dir.filePath("t.stl");
  QByteArray binary(84, '\0');
  binary[80] = 1;
  binary.append(QByteArray(50, '\0'));
  // A header may start like an ASCII file
  binary.replace(0, 5, "solid");
  writeFile(path, binary);
  EXPECT_EQ(stlPartNames(path), QStringList{kUnnamedStlPart});
  StlPatch patch;
  patch.name = "all";
  patch.parts = QStringList{kUnnamedStlPart};
  QString error;
  ASSERT_TRUE(writeStlWithPatches(path, target, {patch}, &error)) << error.toStdString();
  EXPECT_EQ(stlPartNames(target), QStringList{"all"});
  EXPECT_EQ(readFile(target).count("vertex "), 3);
}

TEST(StlFileTest, APatchWithNoTrianglesIsAnError) {
  QTemporaryDir dir;
  const QString path = dir.filePath("s.stl"), target = dir.filePath("t.stl");
  writeFile(path, kPartedStl);
  StlPatch patch;
  patch.name = "inlet";
  patch.parts = QStringList{"gone"};
  QString error;
  EXPECT_FALSE(writeStlWithPatches(path, target, {patch}, &error));
  EXPECT_TRUE(error.contains("inlet"));
  EXPECT_FALSE(QFile::exists(target));
}

TEST(StlPatchTest, TheNameGivesTheType) {
  EXPECT_EQ(StlPatch::typeFromName("bottomWall"), "wall");
  EXPECT_EQ(StlPatch::typeFromName("INLET_1"), "inlet");
  EXPECT_EQ(StlPatch::typeFromName("mainOutlet"), "outlet");
  EXPECT_EQ(StlPatch::typeFromName("symmetryPlane"), "symmetry");
  EXPECT_EQ(StlPatch::typeFromName("inletWall"), "wall");
  EXPECT_EQ(StlPatch::typeFromName("body"), "patch");
  StlPatch patch;
  for (const auto &[type, foamType] : {std::pair{"wall", "wall"}, {"symmetry", "symmetry"}, {"inlet", "patch"}, {"outlet", "patch"}, {"patch", "patch"}}) {
    patch.type = type;
    EXPECT_EQ(patch.foamType(), foamType);
  }
}

TEST_F(MeshWorkflowTest, CreatingAPatchWritesTheCasesStlKeepsTheOriginalAndIsSaved) {
  createProject();
  addStl(kPartedStl);
  const QString original = m_project.geometryFiles().first();
  const QString triSurface = m_project.caseDirectory() + "/constant/triSurface/part.stl";

  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"a", "c"}));
  EXPECT_EQ(stlBlockNames(triSurface), (QStringList{"inlet", "part_rest"}));
  EXPECT_EQ(readFile(original), kPartedStl);
  ASSERT_EQ(m_workflow.stlPatches().size(), 2);
  EXPECT_EQ(m_workflow.stlPatches()[0].toMap()["type"], "inlet");
  EXPECT_EQ(m_workflow.stlPatches()[1].toMap()["type"], "wall");
  EXPECT_TRUE(m_workflow.stlPatches()[1].toMap()["rest"].toBool());

  const QString foam = m_project.filePath();
  EXPECT_FALSE(m_project.isModified());
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(foam));
  ASSERT_EQ(reopened.caseModel().stlPatches["part"].size(), 2);
  EXPECT_TRUE(reopened.caseModel().stlPatches["part"][1].rest);
  EXPECT_EQ(reopened.caseModel().stlPatches["part"][1].parts, QStringList{"b"});
  EXPECT_EQ(reopened.caseModel().stlPatches["part"][0].name, "inlet");
  EXPECT_EQ(reopened.caseModel().stlPatches["part"][0].parts, (QStringList{"a", "c"}));
}

TEST_F(MeshWorkflowTest, ThePartsOfAPatchCanMoveGrowAndGoBack) {
  createProject();
  addStl(kPartedStl);
  const QString triSurface = m_project.caseDirectory() + "/constant/triSurface/part.stl";
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"a", "b"}));
  // Taking one moves it
  ASSERT_TRUE(m_workflow.createStlPatch("part", "outlet", {"b"}));
  EXPECT_EQ(stlBlockNames(triSurface), (QStringList{"inlet", "outlet", "part_rest"}));
  // The name it has already gains it
  ASSERT_TRUE(m_workflow.createStlPatch("part", "outlet", {"c"}));
  EXPECT_EQ(stlBlockNames(triSurface), (QStringList{"inlet", "outlet"}));
  // Taking all of one leaves no empty patch
  ASSERT_TRUE(m_workflow.createStlPatch("part", "topWall", {"a"}));
  EXPECT_EQ(stlBlockNames(triSurface), (QStringList{"outlet", "topWall"}));
  m_workflow.removeStlPatch("part", "outlet");
  EXPECT_EQ(stlBlockNames(triSurface), (QStringList{"topWall", "part_rest"}));
  m_workflow.removeStlPatch("part", "topWall");
  EXPECT_EQ(readFile(triSurface), kPartedStl);
  EXPECT_TRUE(m_workflow.stlPatches().isEmpty());
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
}

TEST_F(MeshWorkflowTest, APatchThatCouldNotStayItsOwnIsRefused) {
  createProject();
  addStl(kPartedStl);
  addStl(solid("x", "0 0 5"), "other.stl");
  ASSERT_TRUE(m_workflow.createStlPatch("other", "taken", {"x"}));
  m_workflow.setPatchName(0, "farfield");
  m_errors.clear();
  const struct { const char *name; QStringList parts; } refused[] = {
      {"has space", {"a"}}, {"", {"a"}}, {"1st", {"a"}}, {"ok", {}}, {"ok", {"missing"}},
      {"farfield", {"a"}}, {"taken", {"a"}}, {"other", {"a"}}};
  for (const auto &attempt : refused)
    EXPECT_FALSE(m_workflow.createStlPatch("part", attempt.name, attempt.parts)) << attempt.name;
  EXPECT_FALSE(m_workflow.createStlPatch("nothing", "ok", {"a"}));
  EXPECT_EQ(m_errors.size(), 9);
  EXPECT_EQ(m_workflow.stlPatches().size(), 1);
  // A part's name is free once parts are grouped
  EXPECT_TRUE(m_workflow.createStlPatch("part", "c", {"a"}));
}

TEST_F(MeshWorkflowTest, WhatIsLeftIsOnePatchThatCanBeRenamedAndRetypedButNotRemoved) {
  createProject();
  addStl(kPartedStl);
  const QString triSurface = m_project.caseDirectory() + "/constant/triSurface/part.stl";
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"a"}));
  ASSERT_TRUE(m_workflow.renameStlPatch("part", "part_rest", "body"));
  EXPECT_EQ(m_workflow.stlPatches()[1].toMap()["type"], "wall");
  m_workflow.setStlPatchType("part", "body", "symmetry");
  EXPECT_EQ(m_workflow.stlPatches()[1].toMap()["type"], "symmetry");
  m_workflow.removeStlPatch("part", "body");
  EXPECT_EQ(stlBlockNames(triSurface), (QStringList{"inlet", "body"}));

  // It keeps its name and type as it shrinks, and is gone once it holds nothing
  ASSERT_TRUE(m_workflow.createStlPatch("part", "outlet", {"b"}));
  EXPECT_EQ(stlBlockNames(triSurface), (QStringList{"inlet", "outlet", "body"}));
  EXPECT_EQ(m_workflow.stlPatches()[2].toMap()["type"], "symmetry");
  ASSERT_TRUE(m_workflow.createStlPatch("part", "other", {"c"}));
  EXPECT_EQ(stlBlockNames(triSurface), (QStringList{"inlet", "outlet", "other"}));

  // Removing one gives its parts back to a new rest
  m_workflow.removeStlPatch("part", "other");
  EXPECT_EQ(stlBlockNames(triSurface), (QStringList{"inlet", "outlet", "part_rest"}));
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
}

TEST_F(MeshWorkflowTest, RenamingAPatchChecksTheNameAndFollowsAKeyword) {
  createProject();
  addStl(kPartedStl);
  const QString triSurface = m_project.caseDirectory() + "/constant/triSurface/part.stl";
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"a"}));
  ASSERT_TRUE(m_workflow.createStlPatch("part", "second", {"b"}));
  m_errors.clear();
  EXPECT_FALSE(m_workflow.renameStlPatch("part", "inlet", "second"));
  EXPECT_FALSE(m_workflow.renameStlPatch("part", "inlet", "not valid"));
  EXPECT_EQ(m_errors.size(), 2);
  EXPECT_FALSE(m_workflow.renameStlPatch("part", "missing", "x"));

  // No type in the name keeps what it was set to
  ASSERT_TRUE(m_workflow.renameStlPatch("part", "inlet", "entry"));
  EXPECT_EQ(m_workflow.stlPatches()[0].toMap()["type"], "inlet");
  ASSERT_TRUE(m_workflow.renameStlPatch("part", "entry", "sideWall"));
  EXPECT_EQ(m_workflow.stlPatches()[0].toMap()["type"], "wall");
  EXPECT_EQ(stlBlockNames(triSurface).first(), "sideWall");

  m_errors.clear();
  m_workflow.setStlPatchType("part", "sideWall", "nonsense");
  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_EQ(m_workflow.stlPatches()[0].toMap()["type"], "wall");
}

TEST_F(MeshWorkflowTest, TheRestAvoidsNamesInUseAndAppearsInAnOlderProject) {
  createProject();
  addStl(kPartedStl);
  ASSERT_TRUE(m_workflow.createStlPatch("part", "part_rest", {"a"}));
  EXPECT_EQ(m_workflow.stlPatches()[1].toMap()["name"], "part_rest_2");

  // As a project saved before the rest was kept
  const QString foam = m_project.filePath();
  QJsonObject saved = QJsonDocument::fromJson(readFile(foam)).object();
  QJsonObject byStl = saved["stlPatches"].toObject();
  QJsonArray list = byStl["part"].toArray();
  list.removeAt(1);
  byStl["part"] = list;
  saved["stlPatches"] = byStl;
  writeFile(foam, QJsonDocument(saved).toJson());
  ASSERT_TRUE(m_project.openProject(foam));
  ASSERT_EQ(m_workflow.stlPatches().size(), 2);
  EXPECT_TRUE(m_workflow.stlPatches()[1].toMap()["rest"].toBool());
}

TEST_F(MeshWorkflowTest, APatchFollowsItsStlAndGoesWithItsParts) {
  createProject();
  addStl(kPartedStl);
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"a"}));
  ASSERT_TRUE(m_workflow.renameStl("part", "renamed"));
  EXPECT_EQ(m_workflow.stlPatches()[0].toMap()["stl"], "renamed");

  // Importing a file of that name replaces the parts
  addStl(kPartedStl, "renamed.stl");
  EXPECT_TRUE(m_workflow.stlPatches().isEmpty());

  ASSERT_TRUE(m_workflow.createStlPatch("renamed", "inlet", {"a"}));
  m_project.removeGeometry("renamed");
  EXPECT_TRUE(m_workflow.stlPatches().isEmpty());
}

TEST_F(MeshWorkflowTest, SplittingAgainRemovesThePatchesOnlyIfTheStlChanged) {
  createProject();
  addStl("smooth\n" + kPartedStl);
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"a"}));
  m_workflow.splitStl("part", 30);
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(m_workflow.stlPatches().size(), 2);

  m_project.removeGeometry("part");
  addStl(kPartedStl);
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"a"}));
  m_workflow.splitStl("part", 30);
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_TRUE(m_workflow.stlPatches().isEmpty());
  EXPECT_FALSE(m_project.isModified());
}

TEST_F(MeshWorkflowTest, ADictionaryNamesPatchesAndGivesLayersOnlyToWalls) {
  createProject();
  addStl(kPartedStl);
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"a"}));
  ASSERT_TRUE(m_workflow.createStlPatch("part", "topWall", {"b"}));
  ASSERT_TRUE(m_workflow.createStlPatch("part", "symmetryTop", {"c"}));
  m_workflow.setSnappyValue("layers", 4);
  m_workflow.setSnappyOption("addLayers", true);
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  const QByteArray dict = readFile(m_project.caseDirectory() + "/system/snappyHexMeshDict");
  EXPECT_TRUE(dict.contains("regions { inlet { name inlet; } topWall { name topWall; } symmetryTop { name symmetryTop; } }")) << dict.constData();
  EXPECT_TRUE(dict.contains("inlet { level (2 2); patchInfo { type patch; } }"));
  EXPECT_TRUE(dict.contains("topWall { level (2 2); patchInfo { type wall; } }"));
  EXPECT_TRUE(dict.contains("symmetryTop { level (2 2); patchInfo { type symmetry; } }"));
  EXPECT_TRUE(dict.contains("inlet { nSurfaceLayers 0; }"));
  EXPECT_TRUE(dict.contains("topWall { nSurfaceLayers 4; }"));
  EXPECT_TRUE(dict.contains("symmetryTop { nSurfaceLayers 0; }"));
  // Explicit entries must follow the pattern, which they would otherwise lose to
  EXPECT_LT(dict.indexOf("\"part.*\" { nSurfaceLayers"), dict.indexOf("inlet { nSurfaceLayers"));
}

TEST_F(MeshWorkflowTest, ABlockPatchTakingAPatchsNameBlocksMeshing) {
  createProject();
  addStl(kPartedStl);
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"a"}));
  EXPECT_TRUE(m_workflow.snappyBlockedReason().isEmpty());
  m_workflow.setPatchName(0, "inlet");
  EXPECT_TRUE(m_workflow.snappyBlockedReason().contains("inlet"));
}

TEST_F(MeshWorkflowTest, CheckingAnStlReportsAndAlsoShowsInTheSurfaces) {
  createProject();
  addStl("open");
  QVariantMap report;
  QString checked;
  QObject::connect(&m_workflow, &MeshWorkflow::stlChecked, [&](const QString &id, const QVariantMap &map) { checked = id; report = map; });
  m_workflow.checkStl("part");
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(checked, QStringLiteral("part"));
  EXPECT_FALSE(report["closed"].toBool());
  EXPECT_EQ(report["openEdges"].toInt(), 7);
  EXPECT_FALSE(m_workflow.snappySurfaces()[0].toMap()["report"].toMap()["closed"].toBool());
  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/stlEditing.in.stl"));

  // An edit makes that out of date
  m_workflow.translateStl("part", 1, 0, 0);
  ASSERT_TRUE(waitForJob());
  EXPECT_FALSE(m_workflow.snappySurfaces()[0].toMap().contains("report"));
}

TEST_F(MeshWorkflowTest, RenamingAnStlMovesItsFileBoundsAndSelection) {
  createProject();
  addStl();
  const QVariant bounds = m_workflow.domain()["min"];
  ASSERT_TRUE(m_workflow.renameStl("part", "new name"));
  EXPECT_TRUE(QFile::exists(m_dir.filePath("box/geometry/new name.stl")));
  EXPECT_FALSE(QFile::exists(m_dir.filePath("box/geometry/part.stl")));
  EXPECT_EQ(m_workflow.selectedStl(), QStringLiteral("new name"));
  EXPECT_EQ(m_workflow.stlNames(), QStringList{"new name"});
  EXPECT_EQ(m_project.geometryFiles().first(), m_dir.filePath("box/geometry/new name.stl"));
  EXPECT_FALSE(m_project.isModified());
  EXPECT_EQ(m_workflow.snappySurfaces()[0].toMap()["patch"].toString(), QStringLiteral("new_name"));

  // As the viewport reports next: the domain is not autosized again
  m_workflow.setDomainValue("max", 0, 7);
  m_workflow.setStlBounds({{"new name", boundsList(0, 1, 0, 1, 0, 1)}});
  EXPECT_EQ(m_project.caseModel().blockMesh.max[0], 7);

  const QString file = m_project.filePath();
  ASSERT_TRUE(m_project.openProject(file));
  EXPECT_EQ(m_project.geometryFiles().size(), 1);

  EXPECT_FALSE(m_workflow.renameStl("new name", "a/b"));
  EXPECT_FALSE(m_workflow.renameStl("new name", ""));
  EXPECT_FALSE(m_workflow.renameStl("new name", ".hidden"));
  EXPECT_EQ(m_project.geometryFiles().size(), 1);
}

TEST_F(MeshWorkflowTest, RenamingCannotTakeAnotherStlsName) {
  createProject();
  addStl("one", "a.stl");
  addStl("two", "b.stl");
  EXPECT_FALSE(m_workflow.renameStl("a", "b"));
  EXPECT_EQ(readFile(m_dir.filePath("box/geometry/b.stl")), QByteArray("two"));
  EXPECT_EQ(readFile(m_dir.filePath("box/geometry/a.stl")), QByteArray("one"));
  EXPECT_FALSE(m_errors.isEmpty() && m_project.geometryFiles().size() != 2);
}

TEST_F(MeshWorkflowTest, ABinaryStlIsConvertedToAsciiWhenImported) {
  createProject();
  QStringList edited;
  QObject::connect(&m_workflow, &MeshWorkflow::stlEdited, [&](const QString &path) { edited << path; });
  addStl(binaryStl(2), "part.stl");
  const QString copy = m_dir.filePath("box/geometry/part.stl");
  ASSERT_TRUE(isBinaryStl(copy));

  QCoreApplication::processEvents();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran().last(), QStringLiteral("surfaceConvert stlEditing.in.stlb stlEditing.out.stl"));
  EXPECT_FALSE(isBinaryStl(copy));
  EXPECT_EQ(stlPartNames(copy), QStringList{"patch0"});
  EXPECT_EQ(edited, QStringList{copy});
  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/stlEditing.in.stlb"));
  // The source is left as it was, and an ASCII STL is not converted
  EXPECT_TRUE(isBinaryStl(m_dir.filePath("part.stl")));
  const int before = ran().size();
  addStl("solid a\nendsolid a\n", "b.stl");
  QCoreApplication::processEvents();
  EXPECT_FALSE(m_workflow.convertBinaryStls());
  EXPECT_EQ(ran().size(), before);
}

TEST_F(MeshWorkflowTest, ABinaryStlSurfaceConvertFailsOnIsReportedOnce) {
  createProject();
  addStl(binaryStl(1, "failconvert"), "part.stl");
  QCoreApplication::processEvents();
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_TRUE(isBinaryStl(m_dir.filePath("box/geometry/part.stl")));
  EXPECT_FALSE(m_workflow.convertBinaryStls());
  EXPECT_EQ(m_errors.size(), 1);
}

TEST_F(MeshWorkflowTest, AnStlsUnitScalesItIntoMetres) {
  createProject();
  addStl("solid", "part.stl");
  const QStringList units{"cm", "mm", "in", "ft"};
  const QList<double> factors{0.01, 0.001, 0.0254, 0.3048};
  for (int i = 0; i < units.size(); ++i) {
    m_workflow.setStlUnit("part", units[i]);
    ASSERT_TRUE(waitForJob());
    const QString factor = QString::number(factors[i], 'g', 17);
    EXPECT_EQ(ran().last(), QStringLiteral("surfaceTransformPoints -write-scale (%1 %1 %1) stlEditing.in.stl stlEditing.out.stl").arg(factor));
  }
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
}

TEST_F(MeshWorkflowTest, AnStlInMetresIsLeftAloneAndAnUnknownUnitIsRefused) {
  createProject();
  addStl("solid", "part.stl");
  const int before = ran().size();
  m_workflow.setStlUnit("part", "m");
  EXPECT_FALSE(m_workflow.isBusy());
  EXPECT_EQ(ran().size(), before);
  EXPECT_TRUE(m_errors.isEmpty());

  m_workflow.setStlUnit("part", "yard");
  EXPECT_FALSE(m_workflow.isBusy());
  EXPECT_EQ(m_errors.size(), 1);
}

TEST_F(MeshWorkflowTest, EachPatchCanHaveItsOwnLevelsAndLayers) {
  createProject();
  addStl(kPartedStl);
  ASSERT_TRUE(m_workflow.createStlPatch("part", "topWall", {"a"}));
  ASSERT_TRUE(m_workflow.createStlPatch("part", "inlet", {"b"}));
  m_workflow.setStlPatchType("part", "part_rest", "symmetry");
  m_workflow.setSnappyOption("addLayers", true);
  m_workflow.setPatchName(0, "ground");

  m_workflow.setPatchLevel("inlet", "max", 6);
  m_workflow.setPatchLayers("topWall", 0);
  m_workflow.setPatchLayers("inlet", 7);
  m_workflow.setPatchLayers("ground", 3);

  const auto dict = [this] {
    const CaseModel &model = m_project.caseModel();
    return renderSnappyHexMeshDict(model.snappy, model.blockMesh, {"part"}, SnappyStage::All, {{"part", model.stlPatches.value("part")}});
  };
  const QByteArray text = dict();
  EXPECT_TRUE(text.contains("inlet { level (2 6);")) << text.toStdString();
  EXPECT_TRUE(text.contains("topWall { level (2 2);"));
  EXPECT_TRUE(text.contains("inlet { nSurfaceLayers 7; }"));
  EXPECT_TRUE(text.contains("topWall { nSurfaceLayers 0; }"));
  EXPECT_TRUE(text.contains("part_rest { nSurfaceLayers 0; }"));
  EXPECT_TRUE(text.contains("ground { nSurfaceLayers 3; }"));
  EXPECT_FALSE(text.contains("xMax { nSurfaceLayers"));

  const auto row = [this](const QString &name) {
    for (const QVariant &patch : m_workflow.snappyPatches()) {
      if (patch.toMap()["name"] == name)
        return patch.toMap();
    }
    return QVariantMap{};
  };
  EXPECT_TRUE(row("inlet")["refine"].toBool());
  EXPECT_FALSE(row("ground")["refinable"].toBool());
  EXPECT_TRUE(row("ground")["layersOn"].toBool());
  EXPECT_FALSE(row("topWall")["layersOn"].toBool());
  // Not named by the user, so not listed
  EXPECT_TRUE(row("xMax").isEmpty());
  EXPECT_EQ(row("ground")["kind"].toString(), QStringLiteral("side"));

  // Back to the project's
  m_workflow.resetPatchLayers("topWall");
  EXPECT_TRUE(row("topWall")["layersOn"].toBool());
  EXPECT_FALSE(row("topWall")["layersOwn"].toBool());
  m_workflow.resetPatchLevels("inlet");
  EXPECT_FALSE(row("inlet")["refine"].toBool());
  EXPECT_EQ(row("inlet")["levelMax"].toInt(), 2);
  m_workflow.setPatchLevel("inlet", "max", 6);

  // Follows renames, and is saved
  ASSERT_TRUE(m_workflow.renameStlPatch("part", "inlet", "inflow"));
  EXPECT_EQ(row("inflow")["layers"].toInt(), 7);
  ASSERT_TRUE(m_workflow.renameBlockPatch("ground", "floor"));
  EXPECT_TRUE(row("floor")["layersOn"].toBool());
  EXPECT_EQ(m_project.caseModel().blockMesh.patches[0], QStringLiteral("floor"));
  EXPECT_FALSE(m_workflow.renameBlockPatch("floor", "2bad"));
  EXPECT_FALSE(m_workflow.renameBlockPatch("floor", "topWall"));
  EXPECT_EQ(m_errors.size(), 2);
  m_errors.clear();
  ASSERT_TRUE(m_project.saveProject());
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  EXPECT_EQ(reopened.caseModel().snappy.patchMesh.value("inflow").layers, 7);
  EXPECT_EQ(reopened.caseModel().snappy.patchMesh.value("inflow").levelMax, 6);
}

TEST_F(MeshWorkflowTest, PatchLevelsStayValidAndAWholeStlIsOneRow) {
  createProject();
  addStl();
  ASSERT_EQ(m_workflow.snappyPatches()[0].toMap()["name"].toString(), QStringLiteral("part"));
  m_workflow.setPatchLevel("part", "min", 5);
  EXPECT_EQ(m_project.caseModel().snappy.patchMesh.value("part").levelMax, 5);
  m_workflow.setPatchLevel("part", "max", 4);
  EXPECT_EQ(m_project.caseModel().snappy.patchMesh.value("part").levelMin, 4);
  m_workflow.setPatchLevel("part", "max", 99);
  EXPECT_EQ(m_project.caseModel().snappy.patchMesh.value("part").levelMax, 10);
  m_workflow.setPatchLayers("part", -2); // not a count: ignored
  EXPECT_EQ(m_project.caseModel().snappy.patchMesh.value("part").layers, -1);

  const CaseModel &model = m_project.caseModel();
  const QByteArray text = renderSnappyHexMeshDict(model.snappy, model.blockMesh, {"part"});
  EXPECT_TRUE(text.contains("part { level (4 10);")) << text.toStdString();
  // Without layers on every wall, the STL has none
  EXPECT_TRUE(text.contains(R"("part.*" { nSurfaceLayers 0; })"));
  EXPECT_TRUE(text.contains("addLayers       false;"));
}

// A patch given layers of its own grows them with every wall's layers off, and no other does
TEST_F(MeshWorkflowTest, APatchsOwnLayersNeedNoLayersOnEveryWall) {
  createProject();
  addStl(kPartedStl);
  ASSERT_TRUE(m_workflow.createStlPatch("part", "topWall", {"a"}));
  ASSERT_TRUE(m_workflow.createStlPatch("part", "bottomWall", {"b"}));
  EXPECT_FALSE(m_workflow.snappy()["usesLayers"].toBool());
  m_workflow.setPatchLayers("topWall", 4);
  EXPECT_TRUE(m_workflow.snappy()["usesLayers"].toBool());
  EXPECT_FALSE(m_workflow.snappy()["addLayers"].toBool());

  const CaseModel &model = m_project.caseModel();
  const QByteArray text = renderSnappyHexMeshDict(model.snappy, model.blockMesh, {"part"}, SnappyStage::All,
                                                  {{"part", model.stlPatches.value("part")}});
  EXPECT_TRUE(text.contains("addLayers       true;")) << text.toStdString();
  EXPECT_TRUE(text.contains("topWall { nSurfaceLayers 4; }"));
  EXPECT_TRUE(text.contains("bottomWall { nSurfaceLayers 0; }"));
  EXPECT_TRUE(text.contains(R"("part.*" { nSurfaceLayers 0; })"));
  // The step that adds them is on offer
  bool layersStep = false;
  for (const QVariant &step : m_workflow.snappySteps())
    layersStep = layersStep || step.toMap()["id"] == "layers";
  EXPECT_TRUE(layersStep);
}

TEST_F(MeshWorkflowTest, SettingsOfAGonePatchAreDroppedWhenGenerating) {
  createProject();
  addStl();
  m_workflow.setPatchLevel("nothing", "max", 3);
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(m_project.caseModel().snappy.patchMesh.isEmpty());
}

TEST_F(MeshWorkflowTest, FeatureOptionsReachTheDictionaries) {
  createProject();
  addStl();
  m_workflow.setSnappyValue("featureAngle", 120.5);
  m_workflow.setSnappyValue("featureLevel", 3);
  m_workflow.setSnappyValue("featureMinLength", 0.25);
  m_workflow.setSnappyValue("featureMinEdges", 4);
  m_workflow.setSnappyOption("featureOpenEdges", false);
  m_workflow.setSnappyOption("featureNonManifoldEdges", true);
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();

  const QByteArray extract = readFile(m_project.caseDirectory() + "/system/surfaceFeatureExtractDict");
  EXPECT_TRUE(extract.contains("includedAngle       120.5;")) << extract.toStdString();
  EXPECT_TRUE(extract.contains("minElem             4;"));
  EXPECT_TRUE(extract.contains("minLen              0.25;"));
  EXPECT_TRUE(extract.contains("nonManifoldEdges    yes;"));
  EXPECT_TRUE(extract.contains("openEdges           no;"));
  const QByteArray snappy = readFile(m_project.caseDirectory() + "/system/snappyHexMeshDict");
  EXPECT_TRUE(snappy.contains(R"({ file "part.eMesh"; level 3; })")) << snappy.toStdString();
  EXPECT_TRUE(snappy.contains("implicitFeatureSnap false;"));
  EXPECT_TRUE(snappy.contains("explicitFeatureSnap true;"));
}

TEST_F(MeshWorkflowTest, WithoutFeatureExtractionItDoesNotRunAndSnappyFindsEdgesItself) {
  createProject();
  addStl();
  m_workflow.setSnappyOption("extractFeatures", false);
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();

  EXPECT_FALSE(ran().contains("surfaceFeatureExtract"));
  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/system/surfaceFeatureExtractDict"));
  const QByteArray snappy = readFile(m_project.caseDirectory() + "/system/snappyHexMeshDict");
  EXPECT_FALSE(snappy.contains(".eMesh")) << snappy.toStdString();
  EXPECT_TRUE(snappy.contains("implicitFeatureSnap true;"));
  EXPECT_TRUE(snappy.contains("explicitFeatureSnap false;"));
}

TEST_F(MeshWorkflowTest, FeatureExtractionTurnedOnBetweenStepsRunsBeforeTheNextOne) {
  createProject();
  addStl();
  m_workflow.setSnappyOption("extractFeatures", false);
  m_workflow.runSnappyStep("block");
  ASSERT_TRUE(waitForJob());
  m_workflow.setSnappyOption("extractFeatures", true);
  m_workflow.runSnappyStep("castellated");
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran(), (QStringList{"surfaceCheck", "surfaceFeatureExtract", "snappyHexMesh castellatedMesh"}));
}

TEST_F(MeshWorkflowTest, FeatureOptionsAreValidatedOnlyWhileExtractingAndSaved) {
  createProject();
  addStl();
  EXPECT_TRUE(m_project.caseModel().snappy.extractFeatures);
  m_workflow.setSnappyValue("featureAngle", 200);
  EXPECT_FALSE(m_workflow.snappyBlockedReason().isEmpty());
  m_workflow.setSnappyOption("extractFeatures", false);
  EXPECT_TRUE(m_workflow.snappyBlockedReason().isEmpty());
  m_workflow.setSnappyValue("featureAngle", 90);
  ASSERT_TRUE(m_project.saveProject());

  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  EXPECT_FALSE(reopened.caseModel().snappy.extractFeatures);
  EXPECT_EQ(reopened.caseModel().snappy.featureAngle, 90);
  // Before the option existed, it always ran
  EXPECT_TRUE(SnappySettings::fromJson({}).extractFeatures);
}

TEST_F(MeshWorkflowTest, SnappyStopsAtTheFirstFailureAndSaysWhy) {
  createProject();
  addStl("fatal");
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());

  ASSERT_EQ(m_errors.size(), 1);
  EXPECT_TRUE(m_errors[0].contains("Point (1 2 3) is not inside the mesh.")) << m_errors[0].toStdString();
  EXPECT_TRUE(m_meshReady.isEmpty());
  EXPECT_FALSE(m_workflow.checkReport()["complete"].toBool());
}

TEST_F(MeshWorkflowTest, SnappyMeshOfOnlyTheInsideIsAValidChoiceWithNoWarning) {
  createProject();
  addStl("inside");
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(m_workflow.meshWarnings().isEmpty()) << m_workflow.meshWarnings().join('\n').toStdString();
}

TEST_F(MeshWorkflowTest, SnappyMeshMissingTheSurfaceIsReportedThoughItExitedZero) {
  createProject();
  addStl("missed");
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_EQ(m_workflow.meshWarnings().size(), 1);
  EXPECT_TRUE(m_workflow.meshWarnings()[0].contains("no faces on part"));
}

TEST_F(MeshWorkflowTest, OpenSurfaceIsReportedAndMeshingContinues) {
  createProject();
  addStl("open");
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  const QVariantMap report = m_workflow.snappySurfaces()[0].toMap()["report"].toMap();
  EXPECT_FALSE(report["closed"].toBool());
  EXPECT_EQ(report["openEdges"].toLongLong(), 7);
  ASSERT_EQ(m_workflow.meshWarnings().size(), 1);
  EXPECT_TRUE(m_workflow.meshWarnings()[0].contains("not closed"));
  EXPECT_EQ(m_meshReady.size(), 1);
}

TEST_F(MeshWorkflowTest, SnappyWithNoCellsIsAnError) {
  createProject();
  addStl("empty");
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_TRUE(m_meshReady.isEmpty());
}

TEST_F(MeshWorkflowTest, EditedSnappyDictionaryIsKeptUntilConfirmed) {
  createProject();
  addStl();
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  const QString dict = m_project.caseDirectory() + "/system/snappyHexMeshDict";
  writeFile(dict, "my own settings\n");
  writeFile(dictPath(), "my own block\n");
  m_meshReady.clear();

  m_workflow.generateSnappyMesh();
  EXPECT_FALSE(m_workflow.isBusy());
  ASSERT_EQ(m_conflicts.size(), 1);
  // Both are listed, so confirming cannot replace one the user was not told about
  EXPECT_TRUE(m_conflicts[0].contains("system/snappyHexMeshDict"));
  EXPECT_TRUE(m_conflicts[0].contains("system/blockMeshDict"));
  EXPECT_EQ(readFile(dict), "my own settings\n");

  m_workflow.confirmOverwrite();
  ASSERT_TRUE(waitForJob());
  EXPECT_NE(readFile(dict), "my own settings\n");
  EXPECT_EQ(m_meshReady.size(), 1);
}

TEST_F(MeshWorkflowTest, ConfirmingAfterAHexGenerationRepeatsTheHexGeneration) {
  createProject();
  addStl();
  m_workflow.generateMesh();
  ASSERT_TRUE(waitForJob());
  writeFile(dictPath(), "my own block\n");
  m_workflow.generateMesh();
  ASSERT_EQ(m_conflicts.size(), 1);

  m_workflow.confirmOverwrite();
  ASSERT_TRUE(waitForJob());

  EXPECT_FALSE(QFile::exists(m_project.caseDirectory() + "/system/snappyHexMeshDict"));
  EXPECT_EQ(m_workflow.meshMethod(), QStringLiteral("blockMesh"));
}

TEST_F(MeshWorkflowTest, SurfaceNamesAreUsableUniqueAndNotBlockPatches) {
  BlockMeshSettings domain;
  domain.patches[0] = "wing";
  EXPECT_EQ(MeshWorkflow::surfaceNames({"/a/my part.stl", "/a/my-part.stl", "/a/wing.stl", "/a/2nd.stl", "/a/xMax.stl"}, domain),
            (QStringList{"my_part", "my_part_2", "wing_2", "stl_2nd", "xMax_2"}));
}

TEST_F(MeshWorkflowTest, StlWithAnUnusableNameIsCopiedUnderAUsableOne) {
  createProject();
  addStl("solid", "my part.stl");
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_TRUE(QFile::exists(m_project.caseDirectory() + "/constant/triSurface/my_part.stl"));
  EXPECT_TRUE(readFile(m_project.caseDirectory() + "/system/snappyHexMeshDict").contains("my_part.stl { type triSurfaceMesh; name my_part; }"));
}

TEST_F(MeshWorkflowTest, LocationStartsOutsideTheStlFollowsTheDomainAndCanBeSet) {
  createProject();
  addStl();
  const auto location = [&] { return m_workflow.snappy()["location"].toList(); };

  EXPECT_LT(location()[0].toDouble(), 0);
  EXPECT_TRUE(m_workflow.locationWarning().isEmpty());
  EXPECT_TRUE(m_workflow.snappyBlockedReason().isEmpty());

  m_workflow.moveFace(0, -5);
  EXPECT_LT(location()[0].toDouble(), -4);

  m_workflow.setLocationInMesh(0, 0.5);
  m_workflow.setLocationInMesh(1, 0.5);
  m_workflow.setLocationInMesh(2, 0.5);
  EXPECT_FALSE(m_workflow.locationWarning().isEmpty());

  m_workflow.setLocationInMesh(0, 99);
  EXPECT_FALSE(m_workflow.snappyBlockedReason().isEmpty());
  m_workflow.generateSnappyMesh();
  EXPECT_EQ(m_errors.size(), 1);

  m_workflow.resetLocationInMesh();
  EXPECT_LT(location()[0].toDouble(), -4);
  EXPECT_TRUE(m_workflow.snappyBlockedReason().isEmpty());
}

TEST_F(MeshWorkflowTest, MovedLocationStaysInTheDomainAndOffCellFaces) {
  createProject();
  addStl("solid", "part.stl", boundsList(0, 1, 0, 1, 0, 1));
  for (int side = 0; side < 6; ++side)
    m_workflow.moveFace(side, side % 2 ? 1.0 : 0.0);
  ASSERT_FALSE(m_project.caseModel().blockMesh.validationError().size());
  const BlockMeshSettings domain = m_project.caseModel().blockMesh;
  const auto location = [&] { return m_project.caseModel().snappy.effectiveLocation(m_project.caseModel().blockMesh); };
  const double cell = (domain.max[0] - domain.min[0]) / domain.cells[0];

  // Wherever a drag ends, up to four levels of refinement have no face there
  for (const double target : {0.0, 0.25, 0.5, 0.123, 0.75, 1.0}) {
    m_workflow.moveLocation(0, target);
    const double inCells = (location()[0] - domain.min[0]) / cell * 16;
    EXPECT_GT(std::abs(inCells - std::round(inCells)), 0.01) << target;
    EXPECT_GT(location()[0], domain.min[0]);
    EXPECT_LT(location()[0], domain.max[0]);
  }
  EXPECT_TRUE(m_project.caseModel().snappy.hasLocation);

  // Far outside: stops at the last position within
  m_workflow.moveLocation(1, 1e6);
  EXPECT_LT(location()[1], domain.max[1]);
  EXPECT_TRUE(m_workflow.snappyBlockedReason().isEmpty());

  m_workflow.moveLocation(2, 0.5);
  const double before = location()[2];
  m_workflow.nudgeLocation(2, 1, false);
  EXPECT_NEAR(location()[2] - before, cell, cell * 0.02);
  m_workflow.nudgeLocation(2, -1, true);
  EXPECT_NEAR(location()[2] - before, cell * 7 / 8, cell * 0.02);
}

TEST_F(MeshWorkflowTest, AutomaticLocationIsOutsideABoxStlWithTheSmallerMargin) {
  createProject();
  m_workflow.setAutosizePercent(5);
  addStl();
  EXPECT_TRUE(m_workflow.locationWarning().isEmpty());
}

TEST_F(MeshWorkflowTest, SnappySettingsAreValidatedAndSavedWithTheProject) {
  createProject();
  addStl();
  m_workflow.setSnappyValue("surfaceLevelMin", 3);
  EXPECT_FALSE(m_workflow.snappyBlockedReason().isEmpty()); // above the maximum
  m_workflow.setSnappyValue("surfaceLevelMax", 4);
  EXPECT_TRUE(m_workflow.snappyBlockedReason().isEmpty());
  m_workflow.setSnappyValue("featureLevel", 2.5); // not whole: ignored
  EXPECT_EQ(m_workflow.snappy()["featureLevel"].toInt(), 2);
  m_workflow.setSnappyOption("addLayers", true);
  m_workflow.setSnappyValue("layers", 5);
  m_workflow.setSnappyValue("minThickness", 0.9);
  EXPECT_FALSE(m_workflow.snappyBlockedReason().isEmpty()); // above the final thickness
  m_workflow.setSnappyValue("minThickness", 0.2);
  m_workflow.setSnappyOption("hasRegion", true);
  m_workflow.setLocationInMesh(0, -0.05);
  ASSERT_TRUE(m_project.saveProject());

  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  const SnappySettings &saved = reopened.caseModel().snappy;
  EXPECT_EQ(saved.surfaceLevelMax, 4);
  EXPECT_EQ(saved.layers, 5);
  EXPECT_TRUE(saved.addLayers);
  EXPECT_TRUE(saved.hasRegion);
  EXPECT_TRUE(saved.hasLocation);
  EXPECT_EQ(saved.location[0], -0.05);
  // The box starts a quarter of the STL's size beyond it, kept within the domain
  EXPECT_EQ(saved.regionMin[0], m_project.caseModel().blockMesh.min[0]);
  EXPECT_EQ(saved.regionMax[0], m_project.caseModel().blockMesh.max[0]);

  const QByteArray dict = renderSnappyHexMeshDict(saved, reopened.caseModel().blockMesh, {"part"});
  EXPECT_TRUE(dict.contains("addLayers       true;"));
  EXPECT_TRUE(dict.contains("level (3 4)"));
  EXPECT_TRUE(dict.contains("\"part.*\" { nSurfaceLayers 5; }"));
  EXPECT_TRUE(dict.contains("refinementBox { mode inside; levels ((1e15 1)); }"));
}

TEST_F(MeshWorkflowTest, SnappyIsBlockedWithoutAnStlInTheProjectAndForAnImportedMesh) {
  createProject();
  m_workflow.setStlBounds({{"part", boundsList(0, 1, 0, 1, 0, 1)}});
  EXPECT_FALSE(m_workflow.snappyBlockedReason().isEmpty());

  addStl();
  EXPECT_TRUE(m_workflow.snappyBlockedReason().isEmpty());
  m_workflow.importFluentMesh(fluentFile(), 1);
  ASSERT_TRUE(waitForJob());
  EXPECT_FALSE(m_workflow.snappyBlockedReason().isEmpty());
  m_workflow.setSnappyValue("layers", 9);
  EXPECT_EQ(m_workflow.snappy()["layers"].toInt(), 3);
}

TEST_F(MeshWorkflowTest, SurfacesUpdateWhenTheProjectStoresAnStlAfterItsBoundsArrive) {
  createProject();
  m_workflow.setStlBounds({{"part", boundsList(0, 1, 0, 1, 0, 1)}});
  EXPECT_TRUE(m_workflow.snappySurfaces().isEmpty());
  int changes = 0;
  QObject::connect(&m_workflow, &MeshWorkflow::snappyChanged, [&] { ++changes; });
  const QString path = fluentFile("solid", "part.stl");

  ASSERT_TRUE(m_project.addGeometry(path));

  EXPECT_GT(changes, 0);
  EXPECT_EQ(m_workflow.snappySurfaces().size(), 1);
  EXPECT_TRUE(m_workflow.snappyBlockedReason().isEmpty());
}

TEST_F(MeshWorkflowTest, ProgramThatCannotStartIsDescribedByItsOwnMessage) {
  createProject();
  addStl();
  m_install.addProgram("snappyHexMesh", "echo 'snappyHexMesh: error while loading shared libraries: libkahip.so'\nexit 127\n");
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_EQ(m_errors.size(), 1);
  EXPECT_TRUE(m_errors[0].contains("libkahip.so")) << m_errors[0].toStdString();
}

TEST(SurfaceCheckReportTest, ParsesRealOutput) {
  const SurfaceCheckReport closed = SurfaceCheckReport::parse(
      "Triangles    : 1280 in 1 region(s)\nBounding Box : (-0.5 -0.5 -0.5) (0.5 0.5 0.5)\n"
      "Surface has no illegal triangles.\nSurface is closed. All edges connected to two faces.\n");
  EXPECT_TRUE(closed.complete);
  EXPECT_TRUE(closed.closed);
  EXPECT_EQ(closed.triangles, 1280);
  EXPECT_FALSE(closed.illegalTriangles);
  EXPECT_EQ(closed.boundingBox, QStringLiteral("(-0.5 -0.5 -0.5) (0.5 0.5 0.5)"));

  const SurfaceCheckReport open = SurfaceCheckReport::parse(
      "Surface is not closed since not all edges (1917) connected to two faces:\n");
  EXPECT_TRUE(open.complete);
  EXPECT_FALSE(open.closed);
  EXPECT_EQ(open.openEdges, 1917);

  EXPECT_FALSE(SurfaceCheckReport::parse("--> FOAM FATAL ERROR\n").complete);
}

TEST(DecomposeParDictTest, PiecesMultiplyToTheCountAndCutTheLongestSideFirst) {
  BlockMeshSettings domain;
  domain.min = {0, 0, 0};
  domain.max = {4, 1, 1};
  EXPECT_TRUE(renderDecomposeParDict(4, domain).contains("n       (4 1 1);"));
  domain.max = {1, 1, 1};
  EXPECT_TRUE(renderDecomposeParDict(8, domain).contains("n       (2 2 2);"));
  EXPECT_TRUE(renderDecomposeParDict(7, domain).contains("n       (7 1 1);"));
  const QByteArray dict = renderDecomposeParDict(12, domain);
  EXPECT_TRUE(dict.contains("numberOfSubdomains 12;"));
  EXPECT_TRUE(dict.contains("n       (3 2 2);"));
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

TEST(CheckMeshReportTest, ReadsCellTypesAndWhatEachCheckFlagged) {
  const CheckMeshReport report = CheckMeshReport::parse(R"(Overall number of cells of each type:
    hexahedra:     132768
    prisms:        4635
    polyhedra:     4589
    Breakdown of polyhedra by number of faces:
Checking geometry...
 ***High aspect ratio cells found, Max aspect ratio: 1234.5, number of cells 12
  <<Writing 12 cells with high aspect ratio to set highAspectRatioCells
    Min volume = 6.05028e-13. Max volume = 1.2007e-10.  Total volume = 1.74048e-06.  Cell volumes OK.
    Mesh non-orthogonality Max: 75.2 average: 10.1
   *Number of severely non-orthogonal (> 70 degrees) faces: 3.
    Non-orthogonality check OK.
 ***Max skewness = 5.2, 2 highly skew faces detected which may impair the quality of the results

Failed 2 mesh checks.
)");
  ASSERT_EQ(report.cellTypes.size(), 3);
  EXPECT_EQ(report.cellTypes[1], (QPair<QString, qint64>{"prisms", 4635}));
  EXPECT_EQ(report.maxAspectRatio, 1234.5);
  EXPECT_EQ(report.maxSkewness, 5.2);
  EXPECT_EQ(report.minVolume, 6.05028e-13);
  EXPECT_EQ(report.totalVolume, 1.74048e-06);
  EXPECT_EQ(report.failures.size(), 2);
  EXPECT_EQ(report.warnings, QStringList{"Number of severely non-orthogonal (> 70 degrees) faces: 3."});
  EXPECT_EQ(report.status("aspect ratio"), QStringLiteral("failed"));
  EXPECT_EQ(report.status("non-orthogonal"), QStringLiteral("warning"));
  EXPECT_EQ(report.status("skew"), QStringLiteral("failed"));
  EXPECT_EQ(report.status("volume"), QStringLiteral("ok"));
}

TEST(CheckMeshReportTest, TruncatedOutputIsIncomplete) {
  EXPECT_FALSE(CheckMeshReport::parse("Create mesh for time = 0\n--> FOAM FATAL ERROR\n").complete);
}

// Set STORM_TEST_BASHRC to an installed OpenFOAM's etc/bashrc to run this
TEST(MeshWorkflowInstallTest, GeneratedCaseIsAcceptedByRealBlockMeshAndCheckMesh) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";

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
  // Written in binary: a count, then that many triples of doubles between parentheses
  const QByteArray points = readFile(project.caseDirectory() + "/constant/polyMesh/points");
  ASSERT_TRUE(points.contains("format      binary;"));
  const QRegularExpressionMatch count = QRegularExpression(QStringLiteral(R"(\n(\d+)\n\()")).match(QString::fromLatin1(points));
  ASSERT_TRUE(count.hasMatch());
  const qsizetype start = points.indexOf(count.captured(0).toLatin1()) + count.captured(0).size();
  QSet<double> meshX;
  for (qint64 i = 0; i < count.captured(1).toLongLong(); ++i) {
    double x;
    std::memcpy(&x, points.constData() + start + i * 3 * sizeof(double), sizeof(double));
    // Full precision, where text rounded to six digits: the same x up to rounding
    meshX.insert(std::round(x * 1e6) / 1e6);
  }
  const QVariantList previewX = workflow.preview()["x"].toList();
  ASSERT_EQ(meshX.size(), previewX.size());
  for (const QVariant &x : previewX) {
    bool found = false;
    for (const double candidate : meshX)
      found = found || std::abs(candidate - x.toDouble()) < 1e-5;
    EXPECT_TRUE(found) << x.toDouble();
  }
}

// Set STORM_TEST_BASHRC to an installed OpenFOAM's etc/bashrc to run this
TEST(MeshWorkflowInstallTest, NamedPatchesSurviveARoundTripThroughARealFluentMesh) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";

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

namespace {

// A watertight octahedron of half-width r around the origin
QByteArray octahedron(double r) {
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

} // namespace

TEST(MeshWorkflowInstallTest, FeatureOptionsAreAcceptedByTheRealToolsAndChangeWhatIsExtracted) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred,
                   [&](const QString &message) { errors << message; });
  const auto generate = [&] {
    workflow.generateSnappyMesh(true);
    return pumpUntil([&] { return !workflow.isBusy(); }, 300000);
  };

  ASSERT_TRUE(project.newProject(dir.path(), "features", "simpleFoam"));
  const QString stl = dir.filePath("part.stl");
  writeFile(stl, octahedron(0.5));
  ASSERT_TRUE(project.addGeometry(stl));
  workflow.setStlBounds({{"part", boundsList(-0.5, 0.5, -0.5, 0.5, -0.5, 0.5)}});
  workflow.setDomainValue("min", 0, -1);
  workflow.setDomainValue("max", 0, 1);
  workflow.setDomainValue("min", 1, -1);
  workflow.setDomainValue("max", 1, 1);
  workflow.setDomainValue("min", 2, -1);
  workflow.setDomainValue("max", 2, 1);
  for (int axis = 0; axis < 3; ++axis)
    workflow.setDomainValue("cells", axis, 10);
  const QString eMesh = project.caseDirectory() + "/constant/triSurface/part.eMesh";
  // Its 12 edges, whose faces meet at about 109.5 degrees
  const auto edgeCount = [&]() -> int {
    const QByteArray contents = readFile(eMesh);
    const int edges = contents.indexOf("// edges:");
    return edges < 0 ? -1 : QRegularExpression(QStringLiteral("\\d+")).match(QString::fromLatin1(contents.mid(edges))).captured().toInt();
  };

  ASSERT_TRUE(generate());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(workflow.hasMesh());
  EXPECT_EQ(edgeCount(), 12);

  // Below that angle, none is a feature
  workflow.setSnappyValue("featureAngle", 100);
  ASSERT_TRUE(generate());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_EQ(edgeCount(), 0);

  // A length above the whole octahedron's edges drops them
  workflow.setSnappyValue("featureAngle", 150);
  workflow.setSnappyValue("featureMinLength", 100);
  ASSERT_TRUE(generate());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_EQ(edgeCount(), 0);

  // Off: snappyHexMesh must not ask for a file that is not there
  QFile::remove(eMesh);
  workflow.setSnappyOption("extractFeatures", false);
  ASSERT_TRUE(generate());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_FALSE(QFile::exists(eMesh));
  EXPECT_TRUE(workflow.hasMesh());
  EXPECT_TRUE(workflow.checkReport()["complete"].toBool());
}

// Set STORM_TEST_BASHRC to an installed OpenFOAM's etc/bashrc to run this
TEST(MeshWorkflowInstallTest, SnappyMeshesAroundARealStlAndReportsWhatGoesWrong) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred,
                   [&](const QString &message) { errors << message; });
  const auto finish = [&] { return pumpUntil([&] { return !workflow.isBusy(); }, 300000); };

  ASSERT_TRUE(project.newProject(dir.path(), "around", "simpleFoam"));
  const QString stl = dir.filePath("my part.stl");
  writeFile(stl, octahedron(0.5));
  ASSERT_TRUE(project.addGeometry(stl));
  workflow.setStlBounds({{"my part", boundsList(-0.5, 0.5, -0.5, 0.5, -0.5, 0.5)}});
  workflow.setDomainValue("min", 0, -2);
  workflow.setDomainValue("max", 0, 3);
  workflow.setDomainValue("min", 1, -1);
  workflow.setDomainValue("max", 1, 1);
  workflow.setDomainValue("min", 2, -1);
  workflow.setDomainValue("max", 2, 1);
  workflow.setDomainValue("cells", 0, 25);
  workflow.setDomainValue("cells", 1, 10);
  workflow.setDomainValue("cells", 2, 10);
  workflow.setPatchName(0, "inlet");
  workflow.setPatchName(1, "outlet");
  for (int side = 2; side < 6; ++side)
    workflow.setPatchName(side, "farfield");
  workflow.setSnappyOption("addLayers", true);
  workflow.setSnappyOption("hasRegion", true);

  workflow.generateSnappyMesh();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(workflow.meshWarnings().isEmpty()) << workflow.meshWarnings().join('\n').toStdString();
  EXPECT_TRUE(workflow.checkReport()["ok"].toBool());
  EXPECT_GT(workflow.checkReport()["cells"].toLongLong(), 2500);
  const QVariantMap surface = workflow.snappySurfaces()[0].toMap();
  EXPECT_TRUE(surface["report"].toMap()["closed"].toBool());
  EXPECT_EQ(surface["report"].toMap()["triangles"].toInt(), 8);

  const QString boundaryFile = project.caseDirectory() + "/constant/polyMesh/boundary";
  QByteArray boundary = readFile(boundaryFile);
  for (const char *patch : {"inlet", "outlet", "farfield", "my_part"})
    EXPECT_TRUE(boundary.contains(patch)) << patch;
  // Into constant, leaving no time directory
  EXPECT_FALSE(QDir(project.caseDirectory() + "/1").exists());
  EXPECT_FALSE(QDir(project.caseDirectory() + "/2").exists());

  // A point in the STL meshes its inside, for an internal flow: the outer patches are gone
  workflow.setLocationInMesh(0, 0.031);
  workflow.setLocationInMesh(1, 0.023);
  workflow.setLocationInMesh(2, 0.017);
  EXPECT_FALSE(workflow.locationWarning().isEmpty());
  workflow.generateSnappyMesh();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(workflow.meshWarnings().isEmpty()) << workflow.meshWarnings().join('\n').toStdString();
  EXPECT_TRUE(workflow.hasMesh());
  workflow.resetLocationInMesh();

  // One step at a time on two processes reaches the same mesh as one serial run
  const qint64 wholeCells = [&] {
    workflow.setSnappyValue("processors", 1);
    workflow.generateSnappyMesh();
    finish();
    return workflow.checkReport()["cells"].toLongLong();
  }();
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  workflow.setSnappyValue("processors", 2);
  for (const char *step : {"block", "castellated", "snapped", "layers"}) {
    workflow.runSnappyStep(step);
    ASSERT_TRUE(finish());
    ASSERT_TRUE(errors.isEmpty()) << step << errors.join('\n').toStdString();
  }
  workflow.mergeSnappySteps();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(workflow.checkReport()["ok"].toBool());
  // Decomposition changes which cells are refined only slightly
  EXPECT_NEAR(workflow.checkReport()["cells"].toDouble(), double(wholeCells), wholeCells * 0.05);
  EXPECT_TRUE(workflow.meshWarnings().isEmpty()) << workflow.meshWarnings().join('\n').toStdString();

  // On two processes, left decomposed, then reconstructed on request
  workflow.setSnappyOption("reconstruct", false);
  workflow.generateSnappyMesh();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(workflow.meshDecomposed());
  EXPECT_TRUE(workflow.checkReport()["ok"].toBool());
  EXPECT_TRUE(workflow.meshWarnings().isEmpty()) << workflow.meshWarnings().join('\n').toStdString();
  workflow.reconstructMesh();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_FALSE(workflow.meshDecomposed());
  EXPECT_TRUE(readFile(boundaryFile).contains("my_part"));
  workflow.setSnappyValue("processors", 1);

  // Real edits: the check reads back where each one put the surface
  QVariantMap checked;
  QObject::connect(&workflow, &MeshWorkflow::stlChecked, [&](const QString &, const QVariantMap &report) { checked = report; });
  const auto boxAfter = [&] {
    workflow.checkStl("my part");
    EXPECT_TRUE(finish());
    EXPECT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
    EXPECT_TRUE(checked["closed"].toBool());
    EXPECT_EQ(checked["triangles"].toInt(), 8);
    return checked["boundingBox"].toString();
  };
  EXPECT_EQ(boxAfter(), QStringLiteral("(-0.5 -0.5 -0.5) (0.5 0.5 0.5)"));
  workflow.scaleStl("my part", 2, 1, 1);
  ASSERT_TRUE(finish());
  EXPECT_EQ(boxAfter(), QStringLiteral("(-1 -0.5 -0.5) (1 0.5 0.5)"));
  workflow.translateStl("my part", 3, 0, 0);
  ASSERT_TRUE(finish());
  EXPECT_EQ(boxAfter(), QStringLiteral("(2 -0.5 -0.5) (4 0.5 0.5)"));
  // About its own centre it stays put; only its long side turns
  workflow.rotateStl("my part", 2, 90, false);
  ASSERT_TRUE(finish());
  EXPECT_EQ(boxAfter(), QStringLiteral("(2.5 -1 -0.5) (3.5 1 0.5)"));
  // About the origin it goes round to the other axis
  workflow.rotateStl("my part", 2, 90, true);
  ASSERT_TRUE(finish());
  EXPECT_EQ(boxAfter(), QStringLiteral("(-1 2.5 -0.5) (1 3.5 0.5)"));

  // A real split of the stretched octahedron. At 120 degrees no edge is sharp
  // enough. At 30 surfacePatch reports its 8 lone triangles as parts, exits 0, and
  // writes one solid. At 60 it gives 4 parts of 2 triangles. Editing keeps the parts,
  // and each becomes a patch of its own.
  QStringList solids{"none yet"};
  QObject::connect(&workflow, &MeshWorkflow::stlSplit, [&](const QString &, const QStringList &list) { solids = list; });
  workflow.splitStl("my part", 120);
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(solids.isEmpty()) << solids.join(',').toStdString();
  workflow.splitStl("my part", 30);
  ASSERT_TRUE(finish());
  ASSERT_EQ(errors.size(), 1);
  EXPECT_TRUE(errors[0].contains("reported 8 parts but wrote 1")) << errors[0].toStdString();
  errors.clear();
  workflow.splitStl("my part", 60);
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  ASSERT_EQ(solids.size(), 4) << solids.join(',').toStdString();
  const auto solidsInFile = [&] {
    return QString::fromLatin1(readFile(project.geometryFiles().first())).count(QRegularExpression("^solid ", QRegularExpression::MultilineOption));
  };
  EXPECT_EQ(solidsInFile(), 4);
  workflow.translateStl("my part", 1, 0, 0);
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_EQ(solidsInFile(), 4);
  EXPECT_TRUE(boxAfter().startsWith("(0 "));
  workflow.translateStl("my part", -1, -3, 0);
  ASSERT_TRUE(finish());
  workflow.setDomainValue("min", 0, -3);
  workflow.setDomainValue("max", 0, 3);
  workflow.setDomainValue("min", 1, -3);
  workflow.setDomainValue("max", 1, 3);
  workflow.setDomainValue("min", 2, -3);
  workflow.setDomainValue("max", 2, 3);
  workflow.setDomainValue("cells", 0, 12);
  workflow.setDomainValue("cells", 1, 12);
  workflow.setDomainValue("cells", 2, 12);
  workflow.setSnappyOption("hasRegion", false);
  workflow.generateSnappyMesh();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(workflow.meshWarnings().isEmpty()) << workflow.meshWarnings().join('\n').toStdString();
  EXPECT_TRUE(workflow.checkReport()["ok"].toBool());
  const QByteArray splitBoundary = readFile(boundaryFile);
  for (const QString &solid : solids)
    EXPECT_TRUE(splitBoundary.contains(("my_part_" + solid).toLatin1())) << solid.toStdString() << splitBoundary.left(1500).toStdString();

  // A plain block after snappyHexMesh leaves none of its files
  workflow.generateMesh();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_FALSE(QFile::exists(project.caseDirectory() + "/constant/polyMesh/cellLevel"));
  EXPECT_FALSE(readFile(boundaryFile).contains("my_part"));
}

// A box whose triangles are shuffled, so its faces' triangles are not next to each
// other, as in a real STL: a face is then written as several solid blocks of one name
TEST(MeshWorkflowInstallTest, RealSurfaceConvertMakesABinaryStlWithAnAsciiHeaderAscii) {
  for (const char *variable : {"STORM_TEST_BASHRC", "STORM_TEST_FOUNDATION_BASHRC"}) {
    const QString bashrc = qEnvironmentVariable(variable);
    if (bashrc.isEmpty())
      continue;
    SCOPED_TRACE(variable);
    QTemporaryDir dir;
    ProjectManager project;
    FoamJobRunner runner;
    runner.setFoamBashrc(bashrc);
    MeshWorkflow workflow(&project, &runner);
    QStringList errors;
    QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });
    ASSERT_TRUE(project.newProject(dir.path(), "convert", "simpleFoam"));
    // Its header starts with "solid", which OpenFOAM reads as ASCII and fails on
    const QString stl = dir.filePath("part.stl");
    writeFile(stl, binaryStl(4));
    ASSERT_TRUE(project.addGeometry(stl));
    QCoreApplication::processEvents();
    ASSERT_TRUE(pumpUntil([&] { return !workflow.isBusy(); }, 60000));
    ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
    const QString copy = project.geometryFiles().first();
    EXPECT_FALSE(isBinaryStl(copy));
    EXPECT_EQ(readFile(copy).count("facet normal"), 4);
    EXPECT_EQ(stlPartNames(copy), QStringList{"patch0"});
  }
}

TEST(MeshWorkflowInstallTest, RealCleanAndSubsetKeepTheSolidsAndReportTheTriangles) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  QStringList errors;
  QList<QPair<int, int>> counts;
  QVariantMap checked;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });
  QObject::connect(&workflow, &MeshWorkflow::stlRepaired, [&](const QString &, const QString &, int before, int after) {
    counts << qMakePair(before, after);
  });
  QObject::connect(&workflow, &MeshWorkflow::stlChecked, [&](const QString &, const QVariantMap &report) { checked = report; });
  ASSERT_TRUE(project.newProject(dir.path(), "repair", "simpleFoam"));
  const auto finish = [&] { return pumpUntil([&] { return !workflow.isBusy(); }, 60000); };

  // An octahedron with one triangle written twice, then a second solid
  QByteArray text = octahedron(1);
  const int firstFacet = text.indexOf(" facet");
  const QByteArray facet = text.mid(firstFacet, text.indexOf("endfacet") + 9 - firstFacet);
  text.insert(text.indexOf("endsolid"), facet);
  text += "solid lid\n facet normal 0 0 1\n  outer loop\n   vertex 0 0 3\n   vertex 1 0 3\n   vertex 0 1 3\n  endloop\n endfacet\nendsolid lid\n";
  const QString stl = dir.filePath("oct.stl");
  writeFile(stl, text);
  ASSERT_TRUE(project.addGeometry(stl));
  workflow.setStlBounds({{"oct", boundsList(-1, 1, -1, 1, -1, 3)}});

  // The copy and the sliver go; both solids stay
  workflow.cleanStl("oct", 0, 0);
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  ASSERT_EQ(counts.size(), 1);
  EXPECT_EQ(counts.last(), qMakePair(10, 9));
  EXPECT_EQ(stlPartNames(project.geometryFiles().first()), (QStringList{"part", "lid"}));
  // Nothing left to clean
  workflow.cleanStl("oct", 0, 0);
  ASSERT_TRUE(finish());
  EXPECT_EQ(counts.last(), qMakePair(9, 9));

  // Removing what is in a box around the lid leaves the closed octahedron
  workflow.subsetStl("oct", {-2, -2, 2}, {2, 2, 4}, false);
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_EQ(counts.last(), qMakePair(9, 8));
  EXPECT_EQ(stlPartNames(project.geometryFiles().first()), QStringList{"part"});
  workflow.checkStl("oct");
  ASSERT_TRUE(finish());
  EXPECT_TRUE(checked["closed"].toBool());
  EXPECT_EQ(checked["triangles"].toInt(), 8);

  // Keeping only the upper half
  workflow.subsetStl("oct", {-2, -2, 0}, {2, 2, 2}, true);
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_EQ(counts.last(), qMakePair(8, 4));
}

TEST(MeshWorkflowInstallTest, SplitOfAShuffledStlCountsPartsNotBlocks) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  QStringList errors, solids;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });
  QObject::connect(&workflow, &MeshWorkflow::stlSplit, [&](const QString &, const QStringList &list) { solids = list; });
  ASSERT_TRUE(project.newProject(dir.path(), "shuffled", "simpleFoam"));

  const int corners[12][3] = {{0, 2, 1}, {4, 5, 6}, {0, 1, 5}, {2, 3, 7}, {0, 4, 7}, {1, 2, 6},
                              {0, 3, 2}, {4, 6, 7}, {0, 5, 4}, {2, 7, 6}, {0, 7, 3}, {1, 6, 5}};
  const char *const points[8] = {"0 0 0", "1 0 0", "1 1 0", "0 1 0", "0 0 1", "1 0 1", "1 1 1", "0 1 1"};
  QByteArray text = "solid box\n";
  for (const auto &triangle : corners) {
    text += " facet normal 0 0 0\n  outer loop\n";
    for (const int corner : triangle)
      text += QByteArray("   vertex ") + points[corner] + "\n";
    text += "  endloop\n endfacet\n";
  }
  text += "endsolid box\n";
  const QString stl = dir.filePath("box.stl");
  writeFile(stl, text);
  ASSERT_TRUE(project.addGeometry(stl));
  workflow.setStlBounds({{"box", boundsList(0, 1, 0, 1, 0, 1)}});

  workflow.splitStl("box", 30);
  ASSERT_TRUE(pumpUntil([&] { return !workflow.isBusy(); }, 60000));
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_EQ(solids.size(), 6) << solids.join(',').toStdString();
  const int blocks = QString::fromLatin1(readFile(project.geometryFiles().first())).count(QRegularExpression("^solid ", QRegularExpression::MultilineOption));
  EXPECT_GT(blocks, 6) << "the shuffle should make some part take several blocks";
}

TEST(MeshWorkflowInstallTest, OnePatchRefinedAndWithLayersIsWhatTheRealMeshHas) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  QStringList errors, solids;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });
  QObject::connect(&workflow, &MeshWorkflow::stlSplit, [&](const QString &, const QStringList &list) { solids = list; });
  const auto finish = [&] { return pumpUntil([&] { return !workflow.isBusy(); }, 300000); };
  ASSERT_TRUE(project.newProject(dir.path(), "perpatch", "simpleFoam"));

  const int corners[12][3] = {{0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
                              {2, 3, 7}, {2, 7, 6}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}};
  const char *const points[8] = {"0 0 0", "1 0 0", "1 1 0", "0 1 0", "0 0 1", "1 0 1", "1 1 1", "0 1 1"};
  QByteArray text = "solid box\n";
  for (const auto &triangle : corners) {
    text += " facet normal 0 0 0\n  outer loop\n";
    for (const int corner : triangle)
      text += QByteArray("   vertex ") + points[corner] + "\n";
    text += "  endloop\n endfacet\n";
  }
  text += "endsolid box\n";
  const QString stl = dir.filePath("box.stl");
  writeFile(stl, text);
  ASSERT_TRUE(project.addGeometry(stl));
  workflow.setStlBounds({{"box", boundsList(0, 1, 0, 1, 0, 1)}});
  for (int axis = 0; axis < 3; ++axis) {
    workflow.setDomainValue("min", axis, -1);
    workflow.setDomainValue("max", axis, 2);
    workflow.setDomainValue("cells", axis, 12);
  }
  workflow.splitStl("box", 30);
  ASSERT_TRUE(finish());
  ASSERT_EQ(solids.size(), 6) << solids.join(',').toStdString();
  ASSERT_TRUE(workflow.createStlPatch("box", "fineWall", {solids[0]}));
  ASSERT_TRUE(workflow.createStlPatch("box", "plainWall", {solids[1]}));
  workflow.setSnappyValue("surfaceLevelMin", 1);
  workflow.setSnappyValue("surfaceLevelMax", 1);
  workflow.setSnappyValue("featureLevel", 1);

  const auto faces = [&](const QString &patch) {
    const QString boundary = QString::fromUtf8(readFile(project.caseDirectory() + "/constant/polyMesh/boundary"));
    const QRegularExpression entry(patch + QStringLiteral(R"(\s*\{[^}]*nFaces\s+(\d+);)"));
    return entry.match(boundary).captured(1).toLongLong();
  };
  workflow.generateSnappyMesh();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  const qint64 evenFine = faces("fineWall"), evenPlain = faces("plainWall");
  ASSERT_GT(evenFine, 0);
  EXPECT_EQ(evenFine, evenPlain);

  workflow.setPatchLevel("fineWall", "min", 2);
  workflow.generateSnappyMesh();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  // One level finer: four faces for each
  EXPECT_EQ(faces("fineWall"), 4 * evenFine);

  // Layers on one patch and one of the domain's sides, and off another wall
  workflow.setSnappyOption("addLayers", true);
  workflow.setPatchLayers("plainWall", 0);
  workflow.setPatchLayers("fineWall", 2);
  workflow.setPatchLayers("box_rest", 0);
  ASSERT_TRUE(workflow.renameBlockPatch("xMin", "tunnelWall"));
  workflow.setPatchLayers("tunnelWall", 2);
  workflow.generateSnappyMesh();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(workflow.checkReport()["complete"].toBool());
  QDir logs(project.caseDirectory() + "/logs");
  const QByteArray log = readFile(logs.filePath(logs.entryList({"snappyHexMesh-*.log"}, QDir::Files, QDir::Time).first()));
  const QString table = QString::fromUtf8(log.mid(log.lastIndexOf("patch")));
  const auto layersOn = [&table](const QString &patch) {
    return QRegularExpression(patch + QStringLiteral(R"(\s+\d+\s+([\d.]+))")).match(table).captured(1).toDouble();
  };
  EXPECT_GT(layersOn("fineWall"), 0) << table.left(600).toStdString();
  EXPECT_GT(layersOn("tunnelWall"), 0) << table.left(600).toStdString();
  EXPECT_FALSE(table.left(600).contains("plainWall")) << table.left(600).toStdString();
}

TEST(MeshWorkflowInstallTest, PatchesOfAnStlAreRealPatchesInTheMeshAndTheSurfaceStaysClosed) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  QStringList errors, solids;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });
  QObject::connect(&workflow, &MeshWorkflow::stlSplit, [&](const QString &, const QStringList &list) { solids = list; });
  const auto finish = [&] { return pumpUntil([&] { return !workflow.isBusy(); }, 300000); };
  ASSERT_TRUE(project.newProject(dir.path(), "patched", "simpleFoam"));

  const int corners[12][3] = {{0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
                              {2, 3, 7}, {2, 7, 6}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}};
  const char *const points[8] = {"0 0 0", "1 0 0", "1 1 0", "0 1 0", "0 0 1", "1 0 1", "1 1 1", "0 1 1"};
  QByteArray text = "solid box\n";
  for (const auto &triangle : corners) {
    text += " facet normal 0 0 0\n  outer loop\n";
    for (const int corner : triangle)
      text += QByteArray("   vertex ") + points[corner] + "\n";
    text += "  endloop\n endfacet\n";
  }
  text += "endsolid box\n";
  const QString stl = dir.filePath("box.stl");
  writeFile(stl, text);
  ASSERT_TRUE(project.addGeometry(stl));
  workflow.setStlBounds({{"box", boundsList(0, 1, 0, 1, 0, 1)}});
  workflow.setDomainValue("min", 0, -1);
  workflow.setDomainValue("max", 0, 2);
  workflow.setDomainValue("min", 1, -1);
  workflow.setDomainValue("max", 1, 2);
  workflow.setDomainValue("min", 2, -1);
  workflow.setDomainValue("max", 2, 2);
  for (int axis = 0; axis < 3; ++axis)
    workflow.setDomainValue("cells", axis, 12);
  for (int side = 0; side < 6; ++side)
    workflow.setPatchName(side, "farfield");

  workflow.splitStl("box", 30);
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  ASSERT_EQ(solids.size(), 6) << solids.join(',').toStdString();

  ASSERT_TRUE(workflow.createStlPatch("box", "inlet", {solids[0]}));
  ASSERT_TRUE(workflow.createStlPatch("box", "outlet", {solids[1]}));
  ASSERT_TRUE(workflow.createStlPatch("box", "symmetryTop", {solids[2]}));
  ASSERT_TRUE(workflow.createStlPatch("box", "sideWall", {solids[3], solids[4]}));
  workflow.setSnappyOption("addLayers", true);

  workflow.generateSnappyMesh();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(workflow.meshWarnings().isEmpty()) << workflow.meshWarnings().join('\n').toStdString();
  EXPECT_TRUE(workflow.checkReport()["ok"].toBool());
  EXPECT_TRUE(workflow.snappySurfaces()[0].toMap()["report"].toMap()["closed"].toBool());
  EXPECT_EQ(workflow.snappySurfaces()[0].toMap()["report"].toMap()["triangles"].toInt(), 12);

  const QString boundary = QString::fromUtf8(readFile(project.caseDirectory() + "/constant/polyMesh/boundary"));
  const auto typeOf = [&boundary](const QString &patch) {
    const QRegularExpression entry(QRegularExpression::escape(patch) + "\\s*\\{\\s*type\\s+(\\w+);");
    return entry.match(boundary).captured(1);
  };
  EXPECT_EQ(typeOf("inlet"), "patch") << boundary.toStdString();
  EXPECT_EQ(typeOf("outlet"), "patch");
  EXPECT_EQ(typeOf("symmetryTop"), "symmetry");
  EXPECT_EQ(typeOf("sideWall"), "wall");
  EXPECT_EQ(typeOf("box_rest"), "wall");
  EXPECT_EQ(boundary.count("box_"), 1) << boundary.toStdString();

  // In parallel, the decomposed case must end up with the same patches
  workflow.setSnappyValue("processors", 2);
  workflow.generateSnappyMesh();
  ASSERT_TRUE(finish());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(workflow.checkReport()["ok"].toBool());
  const QString parallelBoundary = QString::fromUtf8(readFile(project.caseDirectory() + "/constant/polyMesh/boundary"));
  EXPECT_TRUE(QRegularExpression("symmetryTop\\s*\\{\\s*type\\s+symmetry;").match(parallelBoundary).hasMatch()) << parallelBoundary.toStdString();

  // The solver's patches can be found by what the project recorded
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(project.filePath()));
  EXPECT_EQ(reopened.caseModel().stlPatches["box"].size(), 5);
}

TEST_F(MeshWorkflowTest, PartsOfAnStlCanBeRenamedAndTheirPatchesFollow) {
  createProject();
  addStl("solid inlet\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\n"
         "endsolid inlet\nsolid walls\nfacet normal 0 0 1\nouter loop\nvertex 1 0 0\nvertex 1 1 0\nvertex 0 1 0\n"
         "endloop\nendfacet\nendsolid walls\n");
  int edited = 0;
  QObject::connect(&m_workflow, &MeshWorkflow::stlEdited, [&] { ++edited; });
  EXPECT_EQ(m_workflow.stlParts()["part"].toStringList(), (QStringList{"inlet", "walls"}));

  EXPECT_TRUE(m_workflow.renameStlPart("part", "inlet", "mainInlet"));
  EXPECT_EQ(edited, 1);
  EXPECT_EQ(m_workflow.stlParts()["part"].toStringList(), (QStringList{"mainInlet", "walls"}));
  const QByteArray contents = readFile(m_project.geometryFiles()[0]);
  EXPECT_TRUE(contents.contains("solid mainInlet\n"));
  EXPECT_TRUE(contents.contains("endsolid mainInlet\n"));
  EXPECT_FALSE(contents.contains("inlet\n"));

  // Names OpenFOAM cannot read, or the STL already has, are refused
  EXPECT_FALSE(m_workflow.renameStlPart("part", "walls", "main inlet"));
  EXPECT_FALSE(m_workflow.renameStlPart("part", "walls", "mainInlet"));
  EXPECT_EQ(m_errors.size(), 2);

  // A patch keeps a part that is renamed
  ASSERT_TRUE(m_workflow.createStlPatch("part", "intake", {"mainInlet"}));
  EXPECT_TRUE(m_workflow.renameStlPart("part", "mainInlet", "port"));
  const QVariantMap intake = m_workflow.stlPatches()[0].toMap();
  EXPECT_EQ(intake["name"].toString(), QStringLiteral("intake"));
  EXPECT_EQ(intake["parts"].toStringList(), QStringList{"port"});
}

TEST_F(MeshWorkflowTest, PatchesOfTheMeshCanBeRenamedInTheCase) {
  createProject();
  addStl();
  QDir().mkpath(polyMesh());
  writeFile(polyMesh() + "/boundary",
            "FoamFile\n{\n    class       polyBoundaryMesh;\n    object      boundary;\n}\n\n2\n(\n"
            "    inlet\n    {\n        type            patch;\n        nFaces          4;\n        startFace       10;\n    }\n"
            "    inletWall\n    {\n        type            wall;\n        inGroups        1(wall);\n        nFaces          6;\n"
            "        startFace       14;\n    }\n)\n");
  ASSERT_TRUE(m_workflow.hasMesh());
  m_meshReady.clear();

  EXPECT_TRUE(m_workflow.renameMeshPatch("inlet", "intake"));
  const QByteArray boundary = readFile(polyMesh() + "/boundary");
  EXPECT_TRUE(boundary.contains("    intake\n    {\n        type            patch;\n        nFaces          4;"));
  EXPECT_TRUE(boundary.contains("    inletWall\n"));
  EXPECT_FALSE(boundary.contains("    inlet\n"));
  // Shown again with its new name
  EXPECT_EQ(m_meshReady, QStringList{m_project.caseDirectory()});

  EXPECT_FALSE(m_workflow.renameMeshPatch("intake", "inletWall"));
  EXPECT_FALSE(m_workflow.renameMeshPatch("intake", "2bad"));
  EXPECT_EQ(m_errors.size(), 2);
  EXPECT_FALSE(m_workflow.renameMeshPatch("missing", "other"));
}

TEST_F(MeshWorkflowTest, APatchOfARegionIsRenamedInItsRegionsMesh) {
  createProject();
  addStl();
  const QByteArray boundary =
      "FoamFile\n{\n    class       polyBoundaryMesh;\n    object      boundary;\n}\n\n2\n(\n"
      "    patch0\n    {\n        type            patch;\n        nFaces          4;\n        startFace       10;\n    }\n"
      "    fluid_to_solid\n    {\n        type            mappedWall;\n        nFaces          6;\n"
      "        startFace       14;\n        sampleRegion    solid;\n        samplePatch     solid_to_fluid;\n    }\n)\n";
  QDir().mkpath(polyMesh());
  writeFile(polyMesh() + "/boundary", boundary);
  const QString region = m_project.caseDirectory() + "/constant/fluid/polyMesh";
  QDir().mkpath(region);
  writeFile(region + "/boundary", boundary);
  ASSERT_TRUE(m_workflow.hasMesh());
  QStringList renamed;
  QObject::connect(&m_workflow, &MeshWorkflow::meshPatchRenamed,
                   [&](const QString &where, const QString &from, const QString &to) { renamed << where + ":" + from + ">" + to; });

  // In the region's mesh only, by <region>/<patch>; the new name may carry the region too
  EXPECT_TRUE(m_workflow.renameMeshPatch("fluid/patch0", "inlet"));
  EXPECT_TRUE(readFile(region + "/boundary").contains("    inlet\n    {\n        type            patch;"));
  EXPECT_TRUE(readFile(polyMesh() + "/boundary").contains("    patch0\n"));
  EXPECT_TRUE(m_workflow.renameMeshPatch("fluid/inlet", "fluid/intake"));
  EXPECT_EQ(renamed, (QStringList{"fluid:patch0>inlet", "fluid:inlet>intake"}));

  // An interface keeps its name, and a name the region has is refused
  EXPECT_FALSE(m_workflow.renameMeshPatch("fluid/fluid_to_solid", "coupled"));
  EXPECT_FALSE(m_workflow.renameMeshPatch("fluid/intake", "fluid_to_solid"));
  EXPECT_EQ(m_errors.size(), 2);
  EXPECT_EQ(renamed.size(), 2);

  // A mesh of one region tells its settings to follow too
  EXPECT_TRUE(m_workflow.renameMeshPatch("patch0", "intake"));
  EXPECT_EQ(renamed.last(), QStringLiteral(":patch0>intake"));
}

// renumberMesh on a mesh STORM made, by each fork's real program: the mesh stays valid
namespace {
void renumbersARealMesh(const QString &bashrc) {
  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  // As Application does, so the fork's options are used
  workflow.setInstallation(bashrc);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });
  ASSERT_TRUE(project.newProject(dir.path(), "box", "simpleFoam"));
  workflow.setStlBounds({{"part", boundsList(0, 1, 0, 1, 0, 1)}});
  workflow.setRenumberMesh(true);
  workflow.generateMesh();
  ASSERT_TRUE(pumpUntil([&] { return !workflow.isBusy(); }, 60000));
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  const QStringList logs = QDir(project.caseDirectory() + "/logs").entryList({"renumberMesh-*.log"});
  ASSERT_EQ(logs.size(), 1);
  EXPECT_TRUE(readFile(project.caseDirectory() + "/logs/" + logs[0]).contains("Writing mesh to \"constant\""));
  EXPECT_TRUE(workflow.checkReport()["ok"].toBool());

  // A field STORM wrote in 0/ is left as it is
  const QByteArray field = "FoamFile { version 2.0; format ascii; class volScalarField; object p; }\n"
                           "dimensions [0 2 -2 0 0 0 0];\ninternalField uniform 0;\n"
                           "boundaryField { \".*\" { type zeroGradient; } }\n";
  writeFile(project.caseDirectory() + "/0/p", field);
  workflow.renumberCurrentMesh();
  ASSERT_TRUE(pumpUntil([&] { return !workflow.isBusy(); }, 60000));
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(workflow.checkReport()["ok"].toBool());
  EXPECT_EQ(readFile(project.caseDirectory() + "/0/p"), field);
}
} // namespace

TEST(MeshWorkflowInstallTest, RealRenumberMeshKeepsAValidMesh) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  renumbersARealMesh(bashrc);
}

TEST(MeshWorkflowInstallTest, RealRenumberMeshKeepsAValidMeshOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  renumbersARealMesh(bashrc);
}

// A geometry's region: its point found inside it, both regions' points in the
// dictionary, the mesh split into them after snappyHexMesh and before the check, the
// report read, and splitMeshRegions' cellToRegion fields gone
TEST_F(MeshWorkflowTest, AGeometrysRegionIsMeshedAndSplitIntoRegions) {
  createProject();
  addStl(octahedron(0.5), "heater.stl", boundsList(-0.5, 0.5, -0.5, 0.5, -0.5, 0.5));
  EXPECT_TRUE(m_workflow.meshRegions().isEmpty());
  m_workflow.setGeometryRegion("heater", "solid");
  QVariantList regions = m_workflow.meshRegions();
  ASSERT_EQ(regions.size(), 2);
  EXPECT_EQ(regions[0].toMap()["name"].toString(), "fluid");
  EXPECT_EQ(regions[0].toMap()["type"].toString(), "fluid");
  const QVariantMap heater = regions[1].toMap();
  EXPECT_EQ(heater["name"].toString(), "heater");
  EXPECT_EQ(heater["type"].toString(), "solid");
  EXPECT_EQ(heater["geometry"].toString(), "heater");
  ASSERT_TRUE(heater["hasLocation"].toBool());
  EXPECT_NE(heater["color"], regions[0].toMap()["color"]);
  const QVariantList at = heater["location"].toList();
  EXPECT_TRUE(stlContains(m_project.geometryFiles().first(), {at[0].toDouble(), at[1].toDouble(), at[2].toDouble()}));
  EXPECT_EQ(m_workflow.geometryRegion("heater"), "solid");
  EXPECT_TRUE(m_workflow.snappyBlockedReason().isEmpty()) << m_workflow.snappyBlockedReason().toStdString();

  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran(), (QStringList{"surfaceCheck", "surfaceFeatureExtract", "snappyHexMesh castellatedMesh snap",
                                "splitMeshRegions -cellZones -overwrite"}));
  const QString dict = QString::fromUtf8(readFile(m_project.caseDirectory() + "/system/snappyHexMeshDict"));
  EXPECT_TRUE(dict.contains("locationsInMesh")) << dict.toStdString();
  EXPECT_TRUE(dict.contains(") heater)"));
  EXPECT_TRUE(dict.contains(") fluid)"));
  const QVariantMap report = m_workflow.regionReport();
  ASSERT_TRUE(report["complete"].toBool());
  EXPECT_TRUE(report["ok"].toBool());
  ASSERT_EQ(report["regions"].toList().size(), 2);
  EXPECT_EQ(report["regions"].toList()[1].toMap()["name"].toString(), "heater");
  EXPECT_EQ(report["regions"].toList()[1].toMap()["type"].toString(), "solid");
  EXPECT_EQ(report["interfaces"].toList().size(), 1);
  EXPECT_EQ(report["interfaces"].toList()[0].toMap()["kind"].toString(), "fluid-solid");
  EXPECT_TRUE(m_workflow.checkReport()["complete"].toBool());
  const QDir caseDirectory(m_project.caseDirectory());
  EXPECT_TRUE(caseDirectory.exists("constant/heater/polyMesh/owner"));
  for (const char *gone : {"0/cellToRegion", "constant/cellToRegion", "0/heater", "system/heater"})
    EXPECT_FALSE(caseDirectory.exists(gone)) << gone;

  // Its region goes with it from meshing when it is suppressed, and the region can go
  m_project.setSuppressed("heater", true);
  EXPECT_FALSE(m_workflow.meshRegions()[1].toMap()["meshed"].toBool());
  m_project.setSuppressed("heater", false);
  m_workflow.setGeometryRegion("heater", "");
  EXPECT_TRUE(m_workflow.meshRegions().isEmpty());
  // One region again: no split, and the regions' meshes gone with the old mesh
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_FALSE(ran().last().startsWith("splitMeshRegions"));
  EXPECT_FALSE(caseDirectory.exists("constant/heater"));
  EXPECT_TRUE(m_workflow.regionReport().isEmpty());
}

// snappyHexMesh leaves a few faces under other geometries' names where surfaces nearly
// touch: after each split, small walls join their region's walls and merges chosen by hand
// are done again (createPatch), interfaces never
TEST_F(MeshWorkflowTest, SmallAndChosenPatchesOfTheRegionsAreMerged) {
  // Each region's boundary: walls, a stray STL patch of the whole mesh's type, a tiny
  // wall, and its interface
  m_install.addProgram("splitMeshRegions", QByteArray(kFakeSplitMeshRegions) + R"SH(
for n in $names; do
cat > constant/$n/polyMesh/boundary <<END
FoamFile { version 2.0; format ascii; class polyBoundaryMesh; object boundary; }
4
(
    walls { type wall; inGroups 1(wall); nFaces 40; startFace 10; }
    stray { type patch; nFaces 3; startFace 50; }
    tiny { type wall; nFaces 2; startFace 53; }
    ${n}_to_other { type mappedWall; nFaces 6; startFace 55; sampleMode nearestPatchFace; }
)
END
done
)SH");
  // Records the region and its dictionary; needs the region's schemes, as the real one does
  m_install.addProgram("createPatch", R"SH(test "$1" = "-region" || exit 2
test -f system/$2/fvSchemes && test -f system/$2/fvSolution || exit 3
echo "createPatch $*" >> ran
cp system/$2/createPatchDict created.$2
)SH");
  createProject();
  addStl(octahedron(0.5), "heater.stl", boundsList(-0.5, 0.5, -0.5, 0.5, -0.5, 0.5));
  m_workflow.setGeometryRegion("heater", "solid");
  m_workflow.setMergeSmallWalls(true, 10);
  // The stray patch is a wall by its role, whatever the whole mesh's type
  CaseSetup setup = m_project.caseModel().setup;
  if (setup.tree.regions.isEmpty())
    setup.tree.regions.append(RegionScope());
  setup.values.set("regions/heater/patches/stray/role", "wall");
  // A fluid's tiny wall with a condition of its own stays
  setup.values.set("regions/fluid/patches/tiny/T/type", "fixedValue");
  m_project.setSetup(setup);

  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  QStringList jobs = ran();
  ASSERT_GE(jobs.size(), 2);
  EXPECT_EQ(jobs.mid(jobs.size() - 2), (QStringList{"splitMeshRegions -cellZones -overwrite", "createPatch -region heater -overwrite"}));
  const QDir caseDirectory(m_project.caseDirectory());
  const QString heater = QString::fromUtf8(readFile(caseDirectory.filePath("created.heater")));
  EXPECT_TRUE(heater.contains("name            walls;")) << heater.toStdString();
  EXPECT_TRUE(heater.contains("patches         (stray tiny);")) << heater.toStdString();
  EXPECT_TRUE(heater.contains("type            wall;"));
  EXPECT_FALSE(heater.contains("_to_"));
  // The schemes written for createPatch, with nothing in them, are gone again
  EXPECT_FALSE(caseDirectory.exists("system/heater/fvSchemes"));
  EXPECT_FALSE(caseDirectory.exists("created.fluid")) << readFile(caseDirectory.filePath("created.fluid")).toStdString();

  // What is due, and the patches offered by hand
  const QVariantMap merging = m_workflow.patchMerging();
  EXPECT_TRUE(merging["split"].toBool());
  EXPECT_TRUE(merging["enabled"].toBool());
  ASSERT_EQ(merging["regions"].toList().size(), 2);

  // By hand: refused for an interface, then the fluid's stray into a new patch; saved, so
  // the next split does it again
  EXPECT_FALSE(m_workflow.mergeMeshPatches("fluid", {"fluid_to_other"}, "walls"));
  EXPECT_FALSE(m_errors.isEmpty());
  m_errors.clear();
  ASSERT_TRUE(m_workflow.mergeMeshPatches("fluid", {"stray"}, "ports"));
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_TRUE(ran().contains("createPatch -region fluid -overwrite"));
  const QString fluid = QString::fromUtf8(readFile(caseDirectory.filePath("created.fluid")));
  EXPECT_TRUE(fluid.contains("name            ports;")) << fluid.toStdString();
  EXPECT_TRUE(fluid.contains("patches         (stray);"));
  EXPECT_TRUE(fluid.contains("type            patch;")) << fluid.toStdString();
  ASSERT_EQ(m_project.caseModel().snappy.patchMerges.size(), 1);
  EXPECT_EQ(m_project.caseModel().snappy.patchMerges[0].into, "ports");

  // Saved with the project
  const SnappySettings settings = m_project.caseModel().snappy;
  const SnappySettings read = SnappySettings::fromJson(settings.toJson());
  ASSERT_EQ(read.patchMerges.size(), 1);
  EXPECT_TRUE(read.patchMerges[0] == settings.patchMerges[0]);
  EXPECT_TRUE(read.mergeSmallWalls);
  EXPECT_EQ(read.smallWallFaces, 10);
}

// A multi-region mesh's block holds every region, not only the STL selected (a water
// block's fluid was selected, and its copper base's point fell outside the block)
TEST_F(MeshWorkflowTest, AMultiRegionDomainFitsEveryGeometry) {
  createProject();
  addStl(octahedron(0.1), "fluid.stl", boundsList(-0.1, 0.1, -0.1, 0.1, -0.1, 0.1));
  addStl(octahedron(0.1), "base.stl", boundsList(-0.3, 0.3, -0.3, 0.3, -0.4, -0.1));
  // The view reports every STL's bounds at once
  m_workflow.setStlBounds({{"fluid", boundsList(-0.1, 0.1, -0.1, 0.1, -0.1, 0.1)},
                           {"base", boundsList(-0.3, 0.3, -0.3, 0.3, -0.4, -0.1)}});
  m_workflow.selectStl("fluid");
  m_workflow.autosize();
  EXPECT_GT(m_project.caseModel().blockMesh.min[2], -0.4);
  m_workflow.setGeometryRegion("fluid", "fluid");
  m_workflow.setGeometryRegion("base", "solid");
  m_workflow.autosize();
  const BlockMeshSettings &domain = m_project.caseModel().blockMesh;
  for (int axis = 0; axis < 2; ++axis) {
    EXPECT_LT(domain.min[axis], -0.3);
    EXPECT_GT(domain.max[axis], 0.3);
  }
  EXPECT_LT(domain.min[2], -0.4);
  EXPECT_GT(domain.max[2], 0.1);
}

// More geometries than the regions' eight colours still each have a colour of their own
// (a shell and tube split in halves had nine, two of them yellow)
TEST_F(MeshWorkflowTest, ManyGeometriesNeverShareAColour) {
  createProject();
  for (int i = 0; i < 24; ++i)
    addStl(octahedron(0.1), QStringLiteral("part%1.stl").arg(i), boundsList(-0.1, 0.1, -0.1, 0.1, -0.1, 0.1));
  m_workflow.setGeometryRegion("part3", "solid");
  const QVariantMap colors = m_workflow.geometryColors();
  ASSERT_EQ(colors.size(), 24);
  QSet<QString> seen;
  for (const QVariant &color : colors) {
    EXPECT_TRUE(QRegularExpression("^#[0-9a-f]{6}$").match(color.toString()).hasMatch()) << color.toString().toStdString();
    EXPECT_NE(color.toString(), MeshWorkflow::regionColor(0));
    seen.insert(color.toString());
  }
  EXPECT_EQ(seen.size(), 24);
  // None near the selection's cyan, #00e5ff, which a selected body is painted in within them
  for (int position = 0; position < 200; ++position) {
    const QString name = MeshWorkflow::regionColor(position);
    const double r = name.mid(1, 2).toInt(nullptr, 16) / 255.0, g = name.mid(3, 2).toInt(nullptr, 16) / 255.0,
                 b = name.mid(5, 2).toInt(nullptr, 16) / 255.0;
    const double high = std::max({r, g, b}), low = std::min({r, g, b});
    if (high <= 0 || (high - low) / high < 0.3)
      continue; // greyish
    // Cyan: red the lowest, green and blue close
    const double hue = high == r ? 0 : high == g ? (2 + (b - r) / (high - low)) / 6 : (4 + (r - g) / (high - low)) / 6;
    EXPECT_FALSE(hue > 0.47 && hue < 0.57) << position << " " << name.toStdString();
  }
}

// With several geometries, each has a colour of its own, a region's geometry its region's;
// the location's ball fits in the thinnest geometry, and the active region's geometry is
// the one the view keeps in sight
TEST_F(MeshWorkflowTest, GeometriesHaveColoursAndTheBallFitsInTheThinnest) {
  createProject();
  addStl(octahedron(0.5), "heater.stl", boundsList(-0.5, 0.5, -0.5, 0.5, -0.5, 0.5));
  EXPECT_TRUE(m_workflow.geometryColors().isEmpty());
  addStl(octahedron(0.05), "pin.stl", boundsList(-0.05, 0.05, -0.05, 0.05, -0.05, 0.05));
  QVariantMap colors = m_workflow.geometryColors();
  ASSERT_EQ(colors.size(), 2);
  EXPECT_NE(colors["heater"], colors["pin"]);
  // None in the default region's colour, which is the space around them
  EXPECT_NE(colors["heater"].toString(), MeshWorkflow::regionColor(0));
  EXPECT_NE(colors["pin"].toString(), MeshWorkflow::regionColor(0));

  m_workflow.setGeometryRegion("heater", "solid");
  colors = m_workflow.geometryColors();
  const QVariantMap heater = m_workflow.meshRegions()[1].toMap();
  EXPECT_EQ(colors["heater"], heater["color"]);
  EXPECT_NE(colors["pin"], heater["color"]);

  // Until measured, the ball is a hundredth of the domain (4 m across); then it fits in the pin
  for (int axis = 0; axis < 3; ++axis) {
    m_workflow.setDomainValue("min", axis, -1);
    m_workflow.setDomainValue("max", axis, 1);
  }
  m_workflow.setActiveRegion(-1);
  const double domain = m_workflow.snappyMarkers()["radius"].toDouble();
  struct {
    void wait(int ms) {
      QEventLoop loop;
      QTimer::singleShot(ms, &loop, &QEventLoop::quit);
      loop.exec();
    }
  } measured;
  for (int i = 0; i < 100 && m_workflow.snappyMarkers()["radius"].toDouble() == domain; ++i)
    measured.wait(100);
  const QVariantMap markers = m_workflow.snappyMarkers();
  EXPECT_LT(markers["radius"].toDouble(), domain);
  EXPECT_LT(2 * markers["radius"].toDouble(), 0.1);
  EXPECT_LT(markers["arrowLength"].toDouble(), 12 * domain);
  EXPECT_TRUE(markers["focus"].toString().isEmpty());
  // The heater's own point: its ball fits in the heater, and the view keeps it in sight
  m_workflow.setActiveRegion(0);
  for (int i = 0; i < 100 && m_workflow.snappyMarkers()["focus"].toString().isEmpty(); ++i)
    measured.wait(100);
  for (int i = 0; i < 50 && m_workflow.snappyMarkers()["radius"].toDouble() <= markers["radius"].toDouble(); ++i)
    measured.wait(100);
  EXPECT_EQ(m_workflow.snappyMarkers()["focus"].toString(), "heater");
  EXPECT_GT(m_workflow.snappyMarkers()["radius"].toDouble(), markers["radius"].toDouble());
}

// Regions added by hand: each its own point, moved while it is the active one, in a colour
// of its own; the view shows the active point with the arrows and the others beside it
TEST_F(MeshWorkflowTest, RegionsAddedByHandHaveTheirOwnPointsAndColours) {
  createProject();
  addStl();
  const QVariantList before = m_workflow.snappyMarkers()["location"].toList();
  EXPECT_EQ(m_workflow.addMeshRegion("solid"), 0);
  EXPECT_EQ(m_workflow.activeRegion(), 0);
  QVariantList regions = m_workflow.meshRegions();
  ASSERT_EQ(regions.size(), 2);
  EXPECT_EQ(regions[1].toMap()["name"].toString(), "solid1");
  // It starts where the active point was, so it has to be moved before it is any use
  EXPECT_EQ(regions[1].toMap()["location"].toList(), before);

  m_workflow.setLocationInMesh(0, 0.3);
  EXPECT_DOUBLE_EQ(m_workflow.meshRegions()[1].toMap()["location"].toList()[0].toDouble(), 0.3);
  EXPECT_EQ(m_workflow.meshRegions()[0].toMap()["location"].toList(), before);
  const QVariantMap markers = m_workflow.snappyMarkers();
  EXPECT_DOUBLE_EQ(markers["location"].toList()[0].toDouble(), 0.3);
  EXPECT_EQ(markers["locationColor"], m_workflow.meshRegions()[1].toMap()["color"]);
  ASSERT_EQ(markers["regions"].toList().size(), 1);
  EXPECT_EQ(markers["regions"].toList()[0].toMap()["name"].toString(), "fluid");

  m_workflow.setActiveRegion(-1);
  m_workflow.setLocationInMesh(0, 0.05);
  EXPECT_DOUBLE_EQ(m_workflow.meshRegions()[0].toMap()["location"].toList()[0].toDouble(), 0.05);
  EXPECT_DOUBLE_EQ(m_workflow.meshRegions()[1].toMap()["location"].toList()[0].toDouble(), 0.3);

  m_workflow.setMeshRegionValue(0, "name", "plate");
  m_workflow.setMeshRegionValue(-1, "name", "air");
  m_workflow.setMeshRegionValue(0, "type", "gas"); // not a type
  regions = m_workflow.meshRegions();
  EXPECT_EQ(regions[0].toMap()["name"].toString(), "air");
  EXPECT_EQ(regions[1].toMap()["name"].toString(), "plate");
  EXPECT_EQ(regions[1].toMap()["type"].toString(), "solid");
  // Saved with the project
  EXPECT_EQ(m_project.caseModel().snappy.regions.size(), 1);
  EXPECT_EQ(m_project.caseModel().snappy.defaultRegion, "air");

  m_workflow.removeMeshRegion(0);
  EXPECT_TRUE(m_workflow.meshRegions().isEmpty());
  EXPECT_EQ(m_workflow.activeRegion(), -1);
}


namespace {

// An octahedron of half-width r around (x, 0, 0), its solid named
QByteArray octahedronAt(double r, double x, const QString &name) {
  QByteArray text = octahedron(r);
  // Shifted along x: every vertex line's first number
  QStringList lines = QString::fromLatin1(text).split('\n');
  for (QString &line : lines) {
    if (!line.trimmed().startsWith("vertex"))
      continue;
    QStringList words = line.trimmed().split(' ', Qt::SkipEmptyParts);
    words[1] = QString::number(words[1].toDouble() + x);
    line = "   " + words.join(' ');
  }
  return lines.join('\n').replace("solid part", "solid " + name).toLatin1();
}

} // namespace

// Real snappyHexMesh and splitMeshRegions (v2606): a solid octahedron in a fluid, its
// region from the geometry; then two solids alone, the space around them removed; then
// two points in one space. Set STORM_TEST_BASHRC to run it.
TEST(MeshWorkflowInstallTest, RegionsAreMeshedSplitAndReported) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });
  const auto generate = [&] {
    workflow.generateSnappyMesh(true);
    return pumpUntil([&] { return !workflow.isBusy(); }, 300000);
  };

  ASSERT_TRUE(project.newProject(dir.path(), "regions", "chtMultiRegionSimpleFoam"));
  const QString heaterFile = dir.filePath("heater.stl");
  writeFile(heaterFile, octahedronAt(0.5, 0, "heater"));
  ASSERT_TRUE(project.addGeometry(heaterFile));
  workflow.setStlBounds({{"heater", boundsList(-0.5, 0.5, -0.5, 0.5, -0.5, 0.5)}});
  const double min[3] = {-1, -1, -1}, max[3] = {2.2, 1, 1};
  for (int axis = 0; axis < 3; ++axis) {
    workflow.setDomainValue("min", axis, min[axis]);
    workflow.setDomainValue("max", axis, max[axis]);
    workflow.setDomainValue("cells", axis, axis == 0 ? 16 : 10);
  }
  workflow.setGeometryRegion("heater", "solid");
  ASSERT_TRUE(generate());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();

  // Two regions whose cells are the whole mesh's, an interface of two mappedWall
  // patches, no cell in no region, every part with a point
  QVariantMap report = workflow.regionReport();
  ASSERT_TRUE(report["complete"].toBool());
  EXPECT_TRUE(report["ok"].toBool()) << QJsonDocument::fromVariant(report).toJson().toStdString();
  QVariantList regions = report["regions"].toList();
  ASSERT_EQ(regions.size(), 2);
  QStringList names;
  qint64 cells = 0;
  for (const QVariant &region : regions) {
    names << region.toMap()["name"].toString();
    EXPECT_GT(region.toMap()["cells"].toInt(), 0);
    cells += region.toMap()["cells"].toInt();
  }
  names.sort();
  EXPECT_EQ(names, (QStringList{"fluid", "heater"}));
  EXPECT_EQ(cells, workflow.checkReport()["cells"].toLongLong());
  EXPECT_EQ(report["unassignedCells"].toInt(), 0);
  EXPECT_EQ(report["parts"].toInt(), 2);
  EXPECT_EQ(report["reachedParts"].toInt(), 2);
  ASSERT_EQ(report["interfaces"].toList().size(), 1);
  const QVariantMap interface = report["interfaces"].toList()[0].toMap();
  EXPECT_GT(interface["faces"].toInt(), 0);
  EXPECT_EQ(interface["kind"].toString(), "fluid-solid");
  const QString caseDirectory = project.caseDirectory();
  const QByteArray heaterBoundary = readFile(caseDirectory + "/constant/heater/polyMesh/boundary");
  EXPECT_TRUE(heaterBoundary.contains("heater_to_fluid")) << heaterBoundary.toStdString();
  EXPECT_TRUE(heaterBoundary.contains("mappedWall"));
  EXPECT_TRUE(readFile(caseDirectory + "/constant/fluid/polyMesh/boundary").contains("fluid_to_heater"));
  EXPECT_FALSE(QFile::exists(caseDirectory + "/0/cellToRegion"));
  EXPECT_FALSE(QFile::exists(caseDirectory + "/constant/cellToRegion"));
  // The whole mesh stays where the view and checkMesh read it
  EXPECT_TRUE(workflow.checkReport()["complete"].toBool());
  EXPECT_TRUE(QFile::exists(caseDirectory + "/constant/polyMesh/owner"));

  // Two solids and not the space around them: that part is removed, and nothing touches
  const QString blockFile = dir.filePath("block.stl");
  writeFile(blockFile, octahedronAt(0.4, 1.3, "block"));
  ASSERT_TRUE(project.addGeometry(blockFile));
  workflow.setGeometryRegion("block", "solid");
  workflow.setMeshRegionValue(-1, "kept", false);
  ASSERT_TRUE(generate());
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  report = workflow.regionReport();
  regions = report["regions"].toList();
  ASSERT_EQ(regions.size(), 2) << QJsonDocument::fromVariant(report).toJson().toStdString();
  EXPECT_EQ(report["interfaces"].toList().size(), 0);
  EXPECT_EQ(report["parts"].toInt(), 3);
  EXPECT_EQ(report["reachedParts"].toInt(), 2);
  EXPECT_FALSE(QDir(caseDirectory + "/constant/fluid").exists()); // the earlier split's, gone
  bool removedWarning = false;
  for (const QVariant &issue : report["issues"].toList())
    removedWarning = removedWarning || issue.toMap()["message"].toString().contains("1 of the 3 parts");
  EXPECT_TRUE(removedWarning) << QJsonDocument::fromVariant(report).toJson().toStdString();

  // Two points in the heater: one region in fact, an error
  workflow.setMeshRegionValue(-1, "kept", true);
  workflow.setGeometryRegion("block", "");
  workflow.addMeshRegion("solid");
  const QVariantList heaterPoint = workflow.meshRegions()[1].toMap()["location"].toList();
  for (int axis = 0; axis < 3; ++axis)
    workflow.setLocationInMesh(axis, heaterPoint[axis].toDouble() + 0.05);
  ASSERT_TRUE(generate());
  report = workflow.regionReport();
  EXPECT_FALSE(report["ok"].toBool()) << QJsonDocument::fromVariant(report).toJson().toStdString();
  bool shared = false;
  for (const QVariant &issue : report["issues"].toList())
    shared = shared || issue.toMap()["message"].toString().contains("in the same part");
  EXPECT_TRUE(shared) << QJsonDocument::fromVariant(report).toJson().toStdString();
}
