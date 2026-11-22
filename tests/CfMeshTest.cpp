#include "FakeFoamInstall.h"
#include "ProjectManager.h"
#include "cfdengine/CaseModel.h"
#include "cfdengine/DictRenderer.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/MeshWorkflow.h"
#include "cfdengine/StlFile.h"
#include "cfdengine/VtmReader.h"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include <array>
#include <functional>
#include <utility>

namespace {

void writeFile(const QString &path, const QByteArray &contents) {
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write(contents);
}

QByteArray readFile(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// The unit cube's six faces, each two triangles with its corners in this order
const int kFaceCorners[6][4] = {{0, 2, 6, 4}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 5, 7, 6}};

struct Triangle {
  double v[3][3];
};

// Every triangle of a unit box in face order, wound outwards so the surface is closed
QVector<Triangle> boxTriangles(int face) {
  const auto corner = [](int i) {
    return std::array<double, 3>{double(i & 1), double((i >> 1) & 1), double((i >> 2) & 1)};
  };
  QVector<Triangle> triangles;
  const int *c = kFaceCorners[face];
  const int order[2][3] = {{0, 1, 2}, {0, 2, 3}};
  for (const auto &pick : order) {
    const auto a = corner(c[pick[0]]), b = corner(c[pick[1]]), d = corner(c[pick[2]]);
    const double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const double w[3] = {d[0] - a[0], d[1] - a[1], d[2] - a[2]};
    const double n[3] = {u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]};
    // Outward: away from the cube's centre, which is at (0.5, 0.5, 0.5)
    const double centre[3] = {(a[0] + b[0] + d[0]) / 3 - 0.5, (a[1] + b[1] + d[1]) / 3 - 0.5, (a[2] + b[2] + d[2]) / 3 - 0.5};
    const bool outward = n[0] * centre[0] + n[1] * centre[1] + n[2] * centre[2] > 0;
    Triangle t;
    const std::array<double, 3> points[3] = {a, outward ? b : d, outward ? d : b};
    for (int i = 0; i < 3; ++i)
      for (int axis = 0; axis < 3; ++axis)
        t.v[i][axis] = points[i][axis];
    triangles << t;
  }
  return triangles;
}

// An ASCII STL of a unit box, one solid per name, each holding the given faces.
// skip drops a triangle and flip turns one inside out, counting across the solids.
QByteArray boxStl(const QVector<QPair<QString, QVector<int>>> &solids, int skip = -1, int flip = -1) {
  QByteArray text;
  int counter = 0;
  for (const auto &solid : solids) {
    text += "solid " + solid.first.toUtf8() + "\n";
    for (const int face : solid.second) {
      for (Triangle t : boxTriangles(face)) {
        const int index = counter++;
        if (index == skip)
          continue;
        if (index == flip)
          std::swap(t.v[1], t.v[2]);
        text += "  facet normal 0 0 0\n    outer loop\n";
        for (const auto &p : t.v) {
          text += QByteArray("      vertex ") + QByteArray::number(p[0]) + ' ' + QByteArray::number(p[1]) + ' ' +
                  QByteArray::number(p[2]) + '\n';
        }
        text += "    endloop\n  endfacet\n";
      }
    }
    text += "endsolid " + solid.first.toUtf8() + "\n";
  }
  return text;
}

// The same box as one binary STL
QByteArray boxBinaryStl() {
  QByteArray bytes(80, '\0');
  QDataStream out(&bytes, QIODevice::Append);
  out.setByteOrder(QDataStream::LittleEndian);
  out.setFloatingPointPrecision(QDataStream::SinglePrecision);
  QVector<Triangle> all;
  for (int face = 0; face < 6; ++face)
    all << boxTriangles(face);
  out << quint32(all.size());
  for (const Triangle &t : all) {
    out << float(0) << float(0) << float(0);
    for (const auto &p : t.v) {
      for (int axis = 0; axis < 3; ++axis)
        out << float(p[axis]);
    }
    out << quint16(0);
  }
  return bytes;
}

// Closed: inlet (x=0), outlet (x=1) and walls (the rest), as the same surface
QByteArray threePatchBox() {
  return boxStl({{QStringLiteral("inlet"), {0}}, {QStringLiteral("outlet"), {1}}, {QStringLiteral("walls"), {2, 3, 4, 5}}});
}

// checkMesh's output for a mesh that passed, as the parser reads it
const char *const kCheckMeshPassed = R"(Mesh stats
    points:           125
    faces:            240
    internal faces:   144
    cells:            64
    faces per cell:   6
    boundary patches: 3

Checking geometry...
    Overall domain bounding box (0 0 0) (1 1 1)
    Max aspect ratio = 1.5 OK.
    Mesh non-orthogonality Max: 12.5 average: 3.25
    Non-orthogonality check OK.
    Max skewness = 0.25 OK.

Mesh OK.

End
)";

// Behaves as the real cartesianMesh does for the files the workflow prepares: it needs
// the dictionary and the surface, and writes a mesh of eight cells
const char *const kFakeCartesianMesh = R"(test -f system/meshDict || exit 3
test -f constant/triSurface/cfMeshSurface.stl || exit 4
grep -q '^surfaceFile' system/meshDict || exit 5
grep -q fail constant/triSurface/cfMeshSurface.stl && exit 1
mkdir -p constant/polyMesh
touch constant/polyMesh/boundary
printf 'nCells: 8\n' > constant/polyMesh/owner
echo cartesianMesh >> ran
)";

} // namespace

// ── StlFile: whether an STL is a closed surface ──────────────────────────────────

TEST(StlClosureTest, ClosedBoxWithSeveralSolidsIsClosedAndCountsThem) {
  QTemporaryDir dir;
  const QString path = dir.filePath("box.stl");
  writeFile(path, threePatchBox());

  const StlClosure closure = stlClosure(path);
  EXPECT_TRUE(closure.closed());
  EXPECT_EQ(closure.solids, 3);
  EXPECT_EQ(closure.triangles, 12);
  EXPECT_EQ(closure.openEdges, 0);
  EXPECT_EQ(closure.misorientedEdges, 0);
}

TEST(StlClosureTest, MissingTriangleLeavesItsThreeEdgesOpen) {
  QTemporaryDir dir;
  const QString path = dir.filePath("open.stl");
  writeFile(path, boxStl({{QStringLiteral("box"), {0, 1, 2, 3, 4, 5}}}, /*skip*/ 0));

  const StlClosure closure = stlClosure(path);
  EXPECT_FALSE(closure.closed());
  EXPECT_EQ(closure.openEdges, 3);
  EXPECT_EQ(closure.triangles, 11);
}

TEST(StlClosureTest, TriangleTurnedInsideOutIsMisoriented) {
  QTemporaryDir dir;
  const QString path = dir.filePath("flipped.stl");
  writeFile(path, boxStl({{QStringLiteral("box"), {0, 1, 2, 3, 4, 5}}}, -1, /*flip*/ 0));

  const StlClosure closure = stlClosure(path);
  EXPECT_FALSE(closure.closed());
  EXPECT_EQ(closure.openEdges, 0);
  EXPECT_GT(closure.misorientedEdges, 0);
}

TEST(StlClosureTest, BinaryBoxIsClosedAsOnePart) {
  QTemporaryDir dir;
  const QString path = dir.filePath("binary.stl");
  writeFile(path, boxBinaryStl());

  const StlClosure closure = stlClosure(path);
  EXPECT_TRUE(closure.closed());
  EXPECT_EQ(closure.triangles, 12);
  EXPECT_EQ(closure.solids, 1);
}

TEST(StlClosureTest, UnreadableFileIsNotClosed) {
  QTemporaryDir dir;
  const StlClosure closure = stlClosure(dir.filePath("missing.stl"));
  EXPECT_FALSE(closure.closed());
  EXPECT_EQ(closure.triangles, 0);
}

// ── Dictionary and settings ──────────────────────────────────────────────────────

TEST(CfMeshDictTest, WritesTheSurfaceAndTheTwoSizesOnly) {
  const QString text = QString::fromUtf8(renderCfMeshDict(CfMeshSettings{}, "constant/triSurface/cfMeshSurface.stl", 0.05, 0.025));

  EXPECT_NE(text.indexOf(QRegularExpression(R"(surfaceFile\s+"constant/triSurface/cfMeshSurface.stl";)")), -1) << text.toStdString();
  EXPECT_NE(text.indexOf(QRegularExpression(R"(maxCellSize\s+0.05;)")), -1) << text.toStdString();
  EXPECT_NE(text.indexOf(QRegularExpression(R"(boundaryCellSize\s+0.025;)")), -1) << text.toStdString();
  EXPECT_NE(text.indexOf("object      meshDict;"), -1) << text.toStdString();
  // No block, snappy, or refinement keywords: cfMesh does not read them
  EXPECT_EQ(text.indexOf("blocks"), -1);
  EXPECT_EQ(text.indexOf("castellatedMesh"), -1);
}

TEST(CfMeshSettingsTest, RoundTripsAndOldProjectsAreAutomatic) {
  CfMeshSettings settings;
  settings.maxCellSize = 0.2;
  settings.boundaryCellSize = 0.05;
  const CfMeshSettings back = CfMeshSettings::fromJson(settings.toJson());
  EXPECT_DOUBLE_EQ(back.maxCellSize, 0.2);
  EXPECT_DOUBLE_EQ(back.boundaryCellSize, 0.05);

  // A project saved before cfMesh has no such object
  const CfMeshSettings old = CfMeshSettings::fromJson(QJsonObject{});
  EXPECT_DOUBLE_EQ(old.maxCellSize, 0);
  EXPECT_DOUBLE_EQ(old.boundaryCellSize, 0);
}

// The closure of an STL is checked on a worker once asked for; this asks, and waits
bool waitForChecks(MeshWorkflow &workflow) {
  workflow.cfMeshSurfaces();
  return pumpUntil([&] { return !workflow.isCheckingStls(); }, 10000);
}

// ── MeshWorkflow with a fake cartesianMesh ───────────────────────────────────────

class CfMeshWorkflowTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_dir.isValid());
    m_install.addProgram("cartesianMesh", kFakeCartesianMesh);
    m_install.addProgram("checkMesh", QByteArray("cat <<'EOF'\n") + kCheckMeshPassed + "EOF\n");
    m_runner.setFoamBashrc(m_install.bashrc());
    QObject::connect(&m_workflow, &MeshWorkflow::errorOccurred, [this](const QString &message) { m_errors << message; });
    QObject::connect(&m_workflow, &MeshWorkflow::overwriteConfirmationRequired,
                     [this](const QString &file, const QString &) { m_conflicts << file; });
    QObject::connect(&m_workflow, &MeshWorkflow::stlClosureReported,
                     [this](const QString &id, const QString &message, bool closed) { m_reports << QStringList{id, message, closed ? "closed" : "open"}; });
    ASSERT_TRUE(m_project.newProject(m_dir.path(), "box", "simpleFoam"));
  }

  // An STL stored in the project, with its bounds reported as the viewport would
  void addStl(const QByteArray &contents, const QString &name = "part") {
    const QString path = m_dir.filePath(name + ".stl");
    writeFile(path, contents);
    ASSERT_TRUE(m_project.addGeometry(path));
    m_workflow.setStlBounds({{name, QVariantList{0.0, 1.0, 0.0, 1.0, 0.0, 1.0}}});
    ASSERT_TRUE(waitForChecks(m_workflow));
  }

  bool waitForJob() { return pumpUntil([&] { return !m_workflow.isBusy(); }, 10000); }
  QString dictPath() const { return m_project.caseDirectory() + "/system/meshDict"; }
  QString polyMesh() const { return m_project.caseDirectory() + "/constant/polyMesh"; }
  QStringList ran() const {
    return QString::fromUtf8(readFile(m_project.caseDirectory() + "/ran")).split('\n', Qt::SkipEmptyParts);
  }

  QTemporaryDir m_dir;
  FakeFoamInstall m_install;
  ProjectManager m_project;
  FoamJobRunner m_runner;
  MeshWorkflow m_workflow{&m_project, &m_runner};
  QStringList m_errors;
  QStringList m_conflicts;
  QList<QStringList> m_reports;
};

TEST_F(CfMeshWorkflowTest, ClosedSolidsBecomePatchesAndTheMeshIsChecked) {
  addStl(threePatchBox());
  ASSERT_EQ(m_workflow.cfMeshBlockedReason(), QString());

  m_workflow.generateCfMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();

  EXPECT_TRUE(m_workflow.hasMesh());
  EXPECT_EQ(m_workflow.meshMethod(), QStringLiteral("cfMesh"));
  EXPECT_EQ(ran(), QStringList{"cartesianMesh"});
  EXPECT_TRUE(m_workflow.checkReport()["ok"].toBool());

  // The three solids are the patches, and the rest of the meshing settings are cfMesh's
  const QByteArray surface = readFile(m_project.caseDirectory() + "/constant/triSurface/cfMeshSurface.stl");
  EXPECT_TRUE(surface.contains("solid inlet")) << surface.toStdString();
  EXPECT_TRUE(surface.contains("solid outlet"));
  EXPECT_TRUE(surface.contains("solid walls"));
  const QString dict = QString::fromUtf8(readFile(dictPath()));
  EXPECT_NE(dict.indexOf(QRegularExpression(R"(maxCellSize\s+0\.05;)")), -1) << dict.toStdString();
  EXPECT_NE(dict.indexOf(QRegularExpression(R"(boundaryCellSize\s+0\.025;)")), -1) << dict.toStdString();
}

TEST_F(CfMeshWorkflowTest, SingleSolidIsOnePatchNamedAfterIt) {
  addStl(boxStl({{QStringLiteral("body"), {0, 1, 2, 3, 4, 5}}}), "part");

  m_workflow.generateCfMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_TRUE(readFile(m_project.caseDirectory() + "/constant/triSurface/cfMeshSurface.stl").contains("solid body"));
}

TEST_F(CfMeshWorkflowTest, PatchesMadeWithCreatePatchReplaceTheSolidsOfThatStl) {
  addStl(threePatchBox());
  ASSERT_TRUE(m_workflow.createStlPatch("part", "mainInlet", {"inlet"}));

  m_workflow.generateCfMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  const QByteArray surface = readFile(m_project.caseDirectory() + "/constant/triSurface/cfMeshSurface.stl");
  EXPECT_TRUE(surface.contains("solid mainInlet"));
  EXPECT_FALSE(surface.contains("solid inlet"));
}

TEST_F(CfMeshWorkflowTest, OpenSurfaceBlocksAndSaysWhy) {
  addStl(boxStl({{QStringLiteral("part"), {0, 1, 2, 3, 4, 5}}}, /*skip*/ 0));

  const QString reason = m_workflow.cfMeshBlockedReason();
  EXPECT_TRUE(reason.contains("not closed")) << reason.toStdString();
  EXPECT_TRUE(reason.contains("3 open edge")) << reason.toStdString();

  m_workflow.generateCfMesh();
  EXPECT_FALSE(m_workflow.isBusy());
  EXPECT_FALSE(m_errors.isEmpty());
  EXPECT_FALSE(m_workflow.hasMesh());
  EXPECT_TRUE(ran().isEmpty());
}

TEST_F(CfMeshWorkflowTest, SameSolidNameInTwoStlsBlocks) {
  addStl(threePatchBox(), "first");
  addStl(threePatchBox(), "second");
  const QString reason = m_workflow.cfMeshBlockedReason();
  EXPECT_TRUE(reason.contains("both have a patch named")) << reason.toStdString();
}

TEST_F(CfMeshWorkflowTest, SolidNameOpenFoamCannotReadBlocks) {
  addStl(boxStl({{QStringLiteral("in let"), {0, 1, 2, 3, 4, 5}}}));
  const QString reason = m_workflow.cfMeshBlockedReason();
  EXPECT_TRUE(reason.contains("cannot name a patch")) << reason.toStdString();
}

TEST_F(CfMeshWorkflowTest, SizesAreAutomaticUntilSetAndTheBoundaryMayNotExceedTheLargest) {
  addStl(threePatchBox());
  QVariantMap sizes = m_workflow.cfMesh();
  EXPECT_DOUBLE_EQ(sizes["maxCellSize"].toDouble(), 0.05);
  EXPECT_DOUBLE_EQ(sizes["boundaryCellSize"].toDouble(), 0.025);
  EXPECT_TRUE(sizes["maxAutomatic"].toBool());

  m_workflow.setCfMeshField("maxCellSize", 0.2);
  m_workflow.setCfMeshField("boundaryCellSize", 0.5);
  sizes = m_workflow.cfMesh();
  EXPECT_DOUBLE_EQ(sizes["maxCellSize"].toDouble(), 0.2);
  EXPECT_FALSE(sizes["maxAutomatic"].toBool());
  EXPECT_TRUE(m_workflow.cfMeshBlockedReason().contains("cannot be larger")) << m_workflow.cfMeshBlockedReason().toStdString();

  m_workflow.setCfMeshField("boundaryCellSize", 0);
  EXPECT_DOUBLE_EQ(m_workflow.cfMesh()["boundaryCellSize"].toDouble(), 0.1);
  EXPECT_EQ(m_workflow.cfMeshBlockedReason(), QString());
}

TEST_F(CfMeshWorkflowTest, SizesAreSavedWithTheProjectAndOldFilesStillOpen) {
  addStl(threePatchBox());
  m_workflow.setCfMeshField("maxCellSize", 0.2);
  m_workflow.setCfMeshField("boundaryCellSize", 0.05);
  ASSERT_TRUE(m_project.saveProject());

  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  EXPECT_DOUBLE_EQ(reopened.caseModel().cfMesh.maxCellSize, 0.2);
  EXPECT_DOUBLE_EQ(reopened.caseModel().cfMesh.boundaryCellSize, 0.05);
  EXPECT_EQ(reopened.caseModel().meshMethod, QString());
}

namespace {
QStringList toolIds(const QVariantList &tools) {
  QStringList ids;
  for (const QVariant &tool : tools)
    ids << tool.toMap()["id"].toString();
  return ids;
}

// Each section of the setup and the optional ones has the next number, the setup's first,
// and every section says what it is for
void expectNumberedInOrder(const QVariantList &tools) {
  int expected = 1;
  bool optional = false;
  for (const QVariant &tool : tools) {
    const QVariantMap map = tool.toMap();
    const QString group = map["group"].toString();
    EXPECT_FALSE(map["summary"].toString().isEmpty()) << map["id"].toString().toStdString();
    if (group != "setup" && group != "optional") {
      EXPECT_EQ(map["step"].toInt(), 0) << map["id"].toString().toStdString();
      continue;
    }
    EXPECT_FALSE(optional && group == "setup") << "a needed section after an optional one";
    optional = optional || group == "optional";
    EXPECT_EQ(map["step"].toInt(), expected++) << map["id"].toString().toStdString();
  }
  EXPECT_GT(expected, 3);
}

QMap<QString, QString> readinessStates(const QVariantList &items) {
  QMap<QString, QString> states;
  for (const QVariant &item : items)
    states[item.toMap()["id"].toString()] = item.toMap()["state"].toString();
  return states;
}
} // namespace

TEST_F(CfMeshWorkflowTest, MeshingMethodIsSavedAndOlderProjectsStartWithTheMethodOfTheirMesh) {
  EXPECT_EQ(m_workflow.meshingMethod(), MeshingMethod::SnappyHexMesh);
  int changes = 0;
  QObject::connect(&m_workflow, &MeshWorkflow::meshingMethodChanged, [&] { ++changes; });
  ASSERT_TRUE(m_workflow.setMeshingMethod("cfMesh"));
  EXPECT_EQ(m_workflow.meshingMethodName(), QStringLiteral("cfMesh"));
  EXPECT_GE(changes, 1);
  ASSERT_TRUE(m_project.saveProject());

  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  EXPECT_EQ(reopened.caseModel().meshingMethod, MeshingMethod::CfMesh);

  // Before the method was saved, the mesh's maker stands for it
  EXPECT_EQ(CaseModel::fromJson(QJsonObject{{"meshMethod", "cfMesh"}}).meshingMethod, MeshingMethod::CfMesh);
  EXPECT_EQ(CaseModel::fromJson(QJsonObject{{"meshMethod", "blockMesh"}}).meshingMethod, MeshingMethod::SnappyHexMesh);
  EXPECT_EQ(CaseModel::fromJson(QJsonObject{}).meshingMethod, MeshingMethod::SnappyHexMesh);
  EXPECT_EQ(CaseModel::fromJson(QJsonObject{{"meshingMethod", "netgen"}}).meshingMethod, MeshingMethod::SnappyHexMesh);

  EXPECT_FALSE(m_workflow.setMeshingMethod("netgen"));
  EXPECT_FALSE(m_workflow.setMeshingMethod(""));
  EXPECT_EQ(m_workflow.meshingMethod(), MeshingMethod::CfMesh);
}

TEST_F(CfMeshWorkflowTest, EachMethodHasItsOwnToolsAndNoProjectHasNone) {
  // In the order to go through them: the needed ones, the optional ones, then the rest
  EXPECT_EQ(toolIds(m_workflow.meshingTools()),
            (QStringList{"background", "patches", "location", "features", "box", "run", "quality"}));
  expectNumberedInOrder(m_workflow.meshingTools());
  ASSERT_TRUE(m_workflow.setMeshingMethod("cfMesh"));
  EXPECT_EQ(toolIds(m_workflow.meshingTools()),
            (QStringList{"cf-mesh", "cf-surfaces", "cf-refine", "cf-layers", "cf-patches", "cf-anisotropic", "cf-cells",
                         "cf-improve", "quality"}));
  expectNumberedInOrder(m_workflow.meshingTools());
  // Improving acts on the mesh made already, as checking does, not on generating
  for (const QVariant &tool : m_workflow.meshingTools()) {
    const QVariantMap map = tool.toMap();
    if (map["id"] == "cf-improve" || map["id"] == "quality")
      EXPECT_EQ(map["group"].toString(), QStringLiteral("build")) << map["id"].toString().toStdString();
  }

  ProjectManager none;
  FoamJobRunner runner;
  MeshWorkflow workflow(&none, &runner);
  EXPECT_EQ(workflow.meshingMethod(), MeshingMethod::None);
  EXPECT_TRUE(workflow.meshingTools().isEmpty());
  EXPECT_FALSE(workflow.meshingBlockedReason().isEmpty());
  EXPECT_FALSE(workflow.setMeshingMethod("cfMesh"));
}

TEST_F(CfMeshWorkflowTest, ReadinessSaysWhatIsMissingAndWhereToFixIt) {
  using States = QMap<QString, QString>;
  // Nothing to mesh yet: the geometry is what is missing, and the rest waits for it
  EXPECT_EQ(readinessStates(m_workflow.meshingReadiness()),
            (States{{"geometry", "blocked"}, {"domain", "pending"}, {"location", "pending"}, {"mesh", "pending"}}));
  for (const QVariant &item : m_workflow.meshingReadiness()) {
    const QVariantMap map = item.toMap();
    EXPECT_FALSE(map["detail"].toString().isEmpty()) << map["id"].toString().toStdString();
    EXPECT_FALSE(map["tool"].toString().isEmpty()) << map["id"].toString().toStdString();
  }
  addStl(threePatchBox());
  EXPECT_EQ(readinessStates(m_workflow.meshingReadiness()),
            (States{{"geometry", "ok"}, {"domain", "ok"}, {"location", "ok"}, {"mesh", "pending"}}));
  // A point outside the domain is the location's problem, and only blocks that
  m_workflow.setLocationInMesh(0, 100);
  EXPECT_EQ(readinessStates(m_workflow.meshingReadiness())["location"], QStringLiteral("blocked"));
  m_workflow.resetLocationInMesh();

  m_workflow.setCfMeshField("maxCellSize", 0.2);
  ASSERT_TRUE(m_workflow.setMeshingMethod("cfMesh"));
  EXPECT_EQ(readinessStates(m_workflow.meshingReadiness()),
            (States{{"geometry", "ok"}, {"closure", "ok"}, {"sizes", "ok"}, {"mesh", "pending"}}));
  m_workflow.setCfMeshField("boundaryCellSize", 1.0);
  EXPECT_EQ(readinessStates(m_workflow.meshingReadiness())["sizes"], QStringLiteral("blocked"));
  m_workflow.setCfMeshField("boundaryCellSize", 0);

  // While it runs, the job says what it does; then the mesh is there and checked
  EXPECT_EQ(m_workflow.stepLabel(), QString());
  m_workflow.generateWithMethod();
  if (m_workflow.isBusy())
    EXPECT_FALSE(m_workflow.stepLabel().isEmpty());
  ASSERT_TRUE(waitForJob());
  EXPECT_EQ(m_workflow.stepLabel(), QString());
  EXPECT_EQ(m_workflow.stepsLeft(), 0);
  EXPECT_NE(readinessStates(m_workflow.meshingReadiness())["mesh"], QStringLiteral("pending"));
}

TEST_F(CfMeshWorkflowTest, GenerateUsesTheMethodAndSwitchingKeepsTheMeshAndSettings) {
  addStl(threePatchBox());
  m_workflow.setCfMeshField("maxCellSize", 0.2);
  ASSERT_TRUE(m_workflow.setMeshingMethod("cfMesh"));
  EXPECT_EQ(m_workflow.meshingBlockedReason(), QString());
  m_workflow.generateWithMethod();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_EQ(ran(), QStringList{"cartesianMesh"});
  EXPECT_EQ(m_workflow.meshMethod(), QStringLiteral("cfMesh"));

  // Only leaving the method that made the mesh asks first
  EXPECT_EQ(m_workflow.methodSwitchWarning("cfMesh"), QString());
  EXPECT_TRUE(m_workflow.methodSwitchWarning("snappyHexMesh").contains("cfMesh"));
  ASSERT_TRUE(m_workflow.setMeshingMethod("snappyHexMesh"));
  EXPECT_TRUE(m_workflow.hasMesh());
  EXPECT_DOUBLE_EQ(m_project.caseModel().cfMesh.maxCellSize, 0.2);
  // Going back to the method that made it needs no warning
  EXPECT_EQ(m_workflow.methodSwitchWarning("cfMesh"), QString());
  EXPECT_EQ(m_workflow.meshingBlockedReason(), m_workflow.snappyBlockedReason());
}

TEST_F(CfMeshWorkflowTest, CfMeshCannotBeChosenOrRunWhereItIsMissing) {
  addStl(threePatchBox());
  ASSERT_TRUE(m_workflow.setMeshingMethod("cfMesh"));
  m_workflow.setCfMeshAvailable(false);
  const QVariantMap cfMesh = m_workflow.meshingMethods().at(1).toMap();
  EXPECT_EQ(cfMesh["id"].toString(), QStringLiteral("cfMesh"));
  EXPECT_FALSE(cfMesh["available"].toBool());
  EXPECT_FALSE(cfMesh["why"].toString().isEmpty());

  // A project set to it keeps it, and says why it cannot generate
  EXPECT_EQ(m_workflow.meshingMethod(), MeshingMethod::CfMesh);
  EXPECT_TRUE(m_workflow.meshingBlockedReason().contains("no cfMesh"));
  m_workflow.generateWithMethod();
  EXPECT_FALSE(m_workflow.isBusy());
  EXPECT_EQ(m_errors.size(), 1);

  ASSERT_TRUE(m_workflow.setMeshingMethod("snappyHexMesh"));
  EXPECT_FALSE(m_workflow.setMeshingMethod("cfMesh"));
}

TEST_F(CfMeshWorkflowTest, EditedMeshDictIsKeptUntilOverwriteIsConfirmed) {
  addStl(threePatchBox());
  m_workflow.generateCfMesh();
  ASSERT_TRUE(waitForJob());
  ASSERT_TRUE(m_errors.isEmpty());

  writeFile(dictPath(), "by hand\n");
  m_workflow.generateCfMesh();
  EXPECT_EQ(m_conflicts, QStringList{"system/meshDict"});
  EXPECT_EQ(readFile(dictPath()), QByteArray("by hand\n"));

  m_workflow.confirmOverwrite();
  ASSERT_TRUE(waitForJob());
  EXPECT_TRUE(readFile(dictPath()).contains("surfaceFile"));
}

TEST_F(CfMeshWorkflowTest, FailedCartesianMeshIsReportedAndNoMeshIsKept) {
  addStl(threePatchBox());
  m_install.addProgram("cartesianMesh", "exit 1\n");

  m_workflow.generateCfMesh();
  ASSERT_TRUE(waitForJob());
  EXPECT_FALSE(m_errors.isEmpty());
  EXPECT_FALSE(m_workflow.hasMesh());
  EXPECT_NE(m_workflow.meshMethod(), QStringLiteral("cfMesh"));
}

TEST_F(CfMeshWorkflowTest, ImportReportSaysWhetherTheSurfaceIsClosed) {
  addStl(threePatchBox(), "closed");
  m_workflow.reportStlClosure("closed");
  ASSERT_TRUE(pumpUntil([&] { return m_reports.size() == 1; }, 10000));
  EXPECT_EQ(m_reports[0][0], "closed");
  EXPECT_EQ(m_reports[0][2], "closed");
  EXPECT_TRUE(m_reports[0][1].contains("3 solids")) << m_reports[0][1].toStdString();

  addStl(boxStl({{QStringLiteral("part"), {0, 1, 2, 3, 4, 5}}}, /*skip*/ 0), "open");
  m_workflow.reportStlClosure("open");
  ASSERT_TRUE(pumpUntil([&] { return m_reports.size() == 2; }, 10000));
  EXPECT_EQ(m_reports[1][2], "open");
  EXPECT_TRUE(m_reports[1][1].contains("Not closed")) << m_reports[1][1].toStdString();
}

TEST_F(CfMeshWorkflowTest, SurfacesListWhatCfMeshWouldTake) {
  addStl(threePatchBox());
  const QVariantList surfaces = m_workflow.cfMeshSurfaces();
  ASSERT_EQ(surfaces.size(), 1);
  const QVariantMap surface = surfaces[0].toMap();
  EXPECT_TRUE(surface["closed"].toBool());
  EXPECT_EQ(surface["solids"].toInt(), 3);
  EXPECT_EQ(surface["patches"].toStringList(), (QStringList{"inlet", "outlet", "walls"}));
}

// Set RYUJIN_TEST_BASHRC to an installed OpenFOAM's etc/bashrc that ships cartesianMesh
// (OpenFOAM 2606 does) to run this
TEST(CfMeshInstallTest, RealCartesianMeshMakesACheckedMeshFromAClosedStl) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_BASHRC is not set";

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });

  ASSERT_TRUE(project.newProject(dir.path(), "box", "simpleFoam"));
  const QString stl = dir.filePath("box.stl");
  writeFile(stl, threePatchBox());
  ASSERT_TRUE(project.addGeometry(stl));
  workflow.setStlBounds({{"box", QVariantList{0.0, 1.0, 0.0, 1.0, 0.0, 1.0}}});
  ASSERT_TRUE(waitForChecks(workflow));
  ASSERT_EQ(workflow.cfMeshBlockedReason(), QString());

  workflow.generateCfMesh();
  ASSERT_TRUE(pumpUntil([&] { return !workflow.isBusy(); }, 120000));
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  ASSERT_TRUE(workflow.hasMesh());
  EXPECT_EQ(workflow.meshMethod(), QStringLiteral("cfMesh"));

  EXPECT_TRUE(workflow.checkReport()["ok"].toBool());
  EXPECT_GT(workflow.checkReport()["cells"].toLongLong(), 0);

  // The real mesh has the three solids as its patches, and the surface stays closed
  const QByteArray boundary = readFile(project.caseDirectory() + "/constant/polyMesh/boundary");
  for (const char *patch : {"inlet", "outlet", "walls"})
    EXPECT_TRUE(boundary.contains(patch)) << boundary.toStdString();
  EXPECT_TRUE(readFile(project.caseDirectory() + "/system/meshDict").contains("maxCellSize"));
}

// Layers on one patch alone add cells, and more than with no layers at all, while layers
// on every wall (the global count) add more again
TEST(CfMeshInstallTest, PatchLayersAloneGrowLayersOnlyOnThatPatch) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_BASHRC is not set";

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });

  ASSERT_TRUE(project.newProject(dir.path(), "box", "simpleFoam"));
  const QString stl = dir.filePath("box.stl");
  writeFile(stl, threePatchBox());
  ASSERT_TRUE(project.addGeometry(stl));
  workflow.setStlBounds({{"box", QVariantList{0.0, 1.0, 0.0, 1.0, 0.0, 1.0}}});
  workflow.setCfMeshField("maxCellSize", 0.25);
  workflow.setCfMeshField("boundaryCellSize", 0.125);

  // Mesh with the current settings and return its cell count
  auto cellsNow = [&]() -> qlonglong {
    workflow.generateCfMesh();
    if (!pumpUntil([&] { return !workflow.isBusy(); }, 120000) || !errors.isEmpty()) {
      ADD_FAILURE() << errors.join('\n').toStdString();
      return -1;
    }
    return workflow.checkReport()["cells"].toLongLong();
  };

  workflow.setCfMeshField("boundaryLayers.enabled", true);
  workflow.setCfMeshField("boundaryLayers.patchesOnly", true);
  const qlonglong none = cellsNow();

  workflow.setCfMeshJson("boundaryLayers.patches", QStringLiteral("[{\"patch\":\"walls\",\"nLayers\":3,"
      "\"thicknessRatio\":0,\"maxFirstLayerThickness\":0,\"allowDiscontinuity\":false}]"));
  const qlonglong onePatch = cellsNow();

  workflow.setCfMeshField("boundaryLayers.patchesOnly", false);
  const qlonglong everywhere = cellsNow();

  ASSERT_GT(none, 0);
  EXPECT_GT(onePatch, none);
  EXPECT_GT(everywhere, onePatch);
}

// ── The whole configuration ─────────────────────────────────────────────────────

namespace {

// Every section of cfMesh's settings set to something, so each is written and read back
CfMeshSettings fullSettings() {
  CfMeshSettings settings;
  settings.method = QStringLiteral("cartesianMesh");
  settings.maxCellSize = 0.25;
  settings.boundaryCellSize = 0.125;
  settings.boundaryCellSizeRefinementThickness = 0.05;
  settings.minCellSize = 0.01;
  settings.keepCellsIntersectingBoundary = true;
  settings.checkForGluedMesh = true;
  settings.enforceGeometryConstraints = true;
  settings.decomposePolyhedra = true;

  CfMeshRefinement local;
  local.name = QStringLiteral("inlet");
  local.cellSize = 0.05;
  local.refinementThickness = 0.1;
  settings.localRefinement.append(local);

  CfMeshRefinement patchSize;
  patchSize.name = QStringLiteral("walls");
  patchSize.cellSize = 0.1;
  settings.patchCellSize.append(patchSize);

  CfMeshObject box;
  box.name = QStringLiteral("wake");
  box.type = QStringLiteral("box");
  box.additionalLevels = 2;
  box.centre = {0.5, 0.5, 0.5};
  box.lengths = {0.2, 0.3, 0.4};
  CfMeshObject hollow;
  hollow.name = QStringLiteral("ring");
  hollow.type = QStringLiteral("hollowCone");
  hollow.cellSize = 0.02;
  hollow.p0 = {0, 0, 0};
  hollow.p1 = {0, 0, 1};
  hollow.radius0Inner = 0.1;
  hollow.radius0Outer = 0.2;
  hollow.radius1Inner = 0.15;
  hollow.radius1Outer = 0.3;
  settings.objectRefinements = {box, hollow};

  CfMeshRefinement surfaceZone;
  surfaceZone.name = QStringLiteral("refineShell");
  surfaceZone.file = QStringLiteral("shell.stl");
  surfaceZone.additionalLevels = 1;
  settings.surfaceRefinements.append(surfaceZone);
  CfMeshRefinement edgeZone;
  edgeZone.name = QStringLiteral("refineEdges");
  edgeZone.file = QStringLiteral("edges.fms");
  edgeZone.cellSize = 0.01;
  settings.edgeRefinements.append(edgeZone);

  settings.layers.enabled = true;
  settings.layers.nLayers = 3;
  settings.layers.thicknessRatio = 1.2;
  settings.layers.maxFirstLayerThickness = 0.02;
  settings.layers.optimise = true;
  settings.layers.untangle = false;
  settings.layers.nSmoothNormals = 7;
  settings.layers.relThicknessTol = 0.5;
  CfMeshPatchLayers walls;
  walls.patch = QStringLiteral("walls");
  walls.nLayers = 0;
  walls.allowDiscontinuity = true;
  settings.layers.patches.append(walls);
  settings.layers.patchesOnly = true;

  CfMeshAnisotropic box2;
  box2.name = QStringLiteral("wakeStretch");
  box2.type = QStringLiteral("box");
  box2.lengths = {1, 1, 1};
  box2.scales = {0.5, 1, 2};
  CfMeshAnisotropic plane;
  plane.name = QStringLiteral("skin");
  plane.type = QStringLiteral("plane");
  plane.origin = {0, 0, 0.1};
  plane.normal = {0, 0, 1};
  plane.scalingDistance = 0.2;
  plane.scalingFactor = 0.5;
  settings.anisotropicSources = {box2, plane};

  settings.keepCellsIntersectingPatches = {QStringLiteral("walls")};
  settings.removeCellsIntersectingPatches = {QStringLiteral("holes")};
  settings.renaming.defaultName = QStringLiteral("farfield");
  settings.renaming.defaultType = QStringLiteral("patch");
  settings.renaming.patches.append(CfMeshRename{QStringLiteral("walls"), QStringLiteral("body"), QStringLiteral("wall")});

  settings.stopAfter = QStringLiteral("surfaceTopology");
  settings.restartFromLatestStep = true;
  settings.qualityLimits.insert(QStringLiteral("maxSkewness"), 4);
  settings.qualityLimits.insert(QStringLiteral("minimumFaceArea"), 0);
  settings.improveLoops = 3;
  settings.improveIterations = 40;
  settings.improveSurfaceIterations = 1;
  settings.improveQualityThreshold = 0.2;
  settings.constrainedCellsSet = QStringLiteral("keepThese");
  settings.featureAngle = 45;
  return settings;
}

} // namespace

TEST(CfMeshSettingsTest, EverySectionSurvivesASaveAndTheDefaultsAreValid) {
  const CfMeshSettings settings = fullSettings();
  EXPECT_EQ(settings.validationError(), QString()) << settings.validationError().toStdString();
  const CfMeshSettings back = CfMeshSettings::fromJson(settings.toJson());
  EXPECT_EQ(back.toJson(), settings.toJson());
  EXPECT_EQ(back.localRefinement.size(), 1);
  EXPECT_EQ(back.objectRefinements.size(), 2);
  EXPECT_EQ(back.layers.patches.size(), 1);
  EXPECT_EQ(back.anisotropicSources.size(), 2);
  EXPECT_EQ(back.renaming.patches.first().type, QStringLiteral("wall"));
  EXPECT_EQ(back.improveLoops, 3);

  // A project from before the full settings has every default
  EXPECT_EQ(CfMeshSettings{}.validationError(), QString());
  EXPECT_EQ(CfMeshSettings::fromJson(QJsonObject{}).method, QStringLiteral("cartesianMesh"));
}

TEST(CfMeshSettingsTest, ValidationNamesWhatIsWrong) {
  auto problem = [](const std::function<void(CfMeshSettings &)> &change) {
    CfMeshSettings settings;
    change(settings);
    return settings.validationError();
  };
  EXPECT_NE(problem([](CfMeshSettings &s) { s.method = "hexMesh"; }).indexOf("hexMesh"), -1);
  EXPECT_NE(problem([](CfMeshSettings &s) { CfMeshRefinement z; z.name = "a"; z.cellSize = 0.1; z.additionalLevels = 1; s.localRefinement.append(z); })
                .indexOf("one of them"), -1);
  EXPECT_NE(problem([](CfMeshSettings &s) { CfMeshRefinement z; z.name = "a b"; z.cellSize = 0.1; s.localRefinement.append(z); })
                .indexOf("valid patch"), -1);
  EXPECT_NE(problem([](CfMeshSettings &s) { CfMeshObject o; o.name = "c"; o.type = "torus"; o.cellSize = 1; s.objectRefinements.append(o); })
                .indexOf("unknown type"), -1);
  EXPECT_NE(problem([](CfMeshSettings &s) { CfMeshObject o; o.name = "c"; o.type = "line"; o.cellSize = 1; s.objectRefinements.append(o); })
                .indexOf("must differ"), -1);
  EXPECT_NE(problem([](CfMeshSettings &s) { s.layers.thicknessRatio = 0.9; }).indexOf("larger than 1"), -1);
  EXPECT_NE(problem([](CfMeshSettings &s) { s.stopAfter = "halfway"; }).indexOf("Unknown workflow step"), -1);
  EXPECT_NE(problem([](CfMeshSettings &s) { s.qualityLimits.insert("maxAngle", 3); }).indexOf("not a limit"), -1);
  EXPECT_NE(problem([](CfMeshSettings &s) { s.featureAngle = 200; }).indexOf("feature angle"), -1);
  EXPECT_NE(problem([](CfMeshSettings &s) { s.surfaceRefinements.append(CfMeshRefinement{"zone", "", 0.1, 0, 0}); })
                .indexOf("surface file"), -1);
}

TEST(CfMeshDictTest, WritesEverySectionInOpenFoamsLayout) {
  const QString text = QString::fromUtf8(renderCfMeshDict(fullSettings(), "constant/triSurface/cfMeshSurface.stl", 0.25, 0.125));
  auto has = [&](const char *pattern) {
    EXPECT_NE(text.indexOf(QRegularExpression(QLatin1String(pattern))), -1) << pattern << "\n" << text.toStdString();
  };
  has(R"(surfaceFile\s+"constant/triSurface/cfMeshSurface.stl";)");
  has(R"(maxCellSize\s+0.25;)");
  has(R"(boundaryCellSizeRefinementThickness\s+0.05;)");
  has(R"(minCellSize\s+0.01;)");
  has(R"(keepCellsIntersectingBoundary\s+yes;)");
  has(R"(checkForGluedMesh\s+yes;)");
  has(R"(enforceGeometryConstraints\s+yes;)");
  has(R"(decomposePolyhedraIntoTetsAndPyrs\s+yes;)");
  has(R"(localRefinement\s*\{[^}]*inlet\s*\{[^}]*cellSize\s+0.05;)");
  has(R"(patchCellSize\s*\{[^}]*walls\s*\{\s*cellSize\s+0.1;\s*\})");
  has(R"(lengthX\s+0.2;)");
  has(R"(radius0_Inner\s+0.1;)");
  has(R"(radius1_Outer\s+0.3;)");
  has(R"(surfaceMeshRefinement\s*\{[^}]*surfaceFile\s+"shell.stl";)");
  has(R"(edgeMeshRefinement\s*\{[^}]*edgeFile\s+"edges.fms";)");
  has(R"(boundaryLayers\s*\{)");
  // Chosen patches only: the global count is written as 0, and the patch's own count follows
  has(R"(boundaryLayers\s*\{\s*nLayers\s+0;)");
  has(R"(patchBoundaryLayers\s*\{[^}]*walls\s*\{[^}]*nLayers\s+0;)");
  has(R"(optimiseLayer\s+yes;)");
  has(R"(untangleLayers\s+no;)");
  has(R"(optimisationParameters\s*\{[^}]*nSmoothNormals\s+7;)");
  has(R"(anisotropicSources\s*\{)");
  has(R"(scaleX\s+0.5;)");
  has(R"(scalingFactor\s+0.5;)");
  has(R"(keepCellsIntersectingPatches\s+\(walls\);)");
  has(R"(removeCellsIntersectingPatches\s+\(holes\);)");
  has(R"(defaultName\s+farfield;)");
  has(R"(newPatchNames\s*\{[^}]*walls\s*\{[^}]*newName\s+body;)");
  has(R"(workflowControls\s*\{[^}]*stopAfter\s+surfaceTopology;)");
  has(R"(restartFromLatestStep\s+yes;)");
  // A zero limit is cfMesh's default, so only the one set is written
  has(R"(meshQualitySettings\s*\{\s*maxSkewness\s+4;\s*\})");
  EXPECT_EQ(text.indexOf("minimumFaceArea"), -1);
}

TEST(CfMeshDictTest, DefaultSettingsWriteTheSurfaceSizesAndTheLayersOnlyWhenTurnedOn) {
  EXPECT_EQ(QString::fromUtf8(renderCfMeshDict(CfMeshSettings{}, "constant/triSurface/x.stl", 1, 0.5))
                .indexOf("boundaryLayers"),
            -1);
  CfMeshSettings on;
  on.layers.enabled = true;
  const QString text = QString::fromUtf8(renderCfMeshDict(on, "constant/triSurface/x.stl", 1, 0.5));
  // The default layers: five, growing by 1.1, the first at half the surface size
  EXPECT_NE(text.indexOf(QRegularExpression(R"(boundaryLayers\s*\{[^}]*nLayers\s+5;)")), -1) << text.toStdString();
  EXPECT_NE(text.indexOf(QRegularExpression(R"(thicknessRatio\s+1\.1;)")), -1) << text.toStdString();
  EXPECT_NE(text.indexOf(QRegularExpression(R"(maxFirstLayerThickness\s+0\.25;)")), -1) << text.toStdString();
  EXPECT_EQ(text.indexOf("localRefinement"), -1);
  EXPECT_NE(text.indexOf("workflowControls"), -1);
}

TEST_F(CfMeshWorkflowTest, SettingAFieldReachesTheSavedSettingsAndBadPathsAreReported) {
  addStl(threePatchBox());
  m_workflow.setCfMeshField("method", "tetMesh");
  m_workflow.setCfMeshField("stopAfter", "surfaceProjection");
  m_workflow.setCfMeshField("boundaryLayers.nLayers", 2);
  m_workflow.setCfMeshField("qualityLimits.maxSkewness", 4);
  EXPECT_EQ(m_project.caseModel().cfMesh.method, QStringLiteral("tetMesh"));
  EXPECT_EQ(m_project.caseModel().cfMesh.stopAfter, QStringLiteral("surfaceProjection"));
  EXPECT_EQ(m_project.caseModel().cfMesh.layers.nLayers, 2);
  EXPECT_DOUBLE_EQ(m_project.caseModel().cfMesh.qualityLimits.value("maxSkewness"), 4);

  // A list is set as a whole, and an entry's field is then changed in place
  QVariantList zones{QVariantMap{{"name", "inlet"}, {"cellSize", 0.05}, {"additionalLevels", 0}, {"refinementThickness", 0}}};
  m_workflow.setCfMeshField("localRefinement", zones);
  m_workflow.setCfMeshField("localRefinement.0.cellSize", 0.02);
  ASSERT_EQ(m_project.caseModel().cfMesh.localRefinement.size(), 1);
  EXPECT_DOUBLE_EQ(m_project.caseModel().cfMesh.localRefinement[0].cellSize, 0.02);

  // Nothing the path does not reach changes the settings
  const QJsonObject before = m_project.caseModel().cfMesh.toJson();
  m_workflow.setCfMeshField("localRefinement.4.cellSize", 0.1);
  m_workflow.setCfMeshField("noSuchSection.value", 1);
  EXPECT_EQ(m_project.caseModel().cfMesh.toJson(), before);
  EXPECT_EQ(m_errors.size(), 2);

  // A cleared count goes back to cfMesh's default, five
  m_workflow.setCfMeshField("boundaryLayers.nLayers", QVariant());
  EXPECT_EQ(m_project.caseModel().cfMesh.layers.nLayers, 5);
}

TEST(VtmReaderTest, ReadsPointsWrittenAsOpenFoamListsAndTheRegions) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  QDir(dir.path()).mkpath("box.vtk/patches");
  writeFile(dir.filePath("box.vtk/facets.vtp"), QByteArray(R"(<VTKFile type="PolyData">
    <PolyData>
        <Piece NumberOfPolys="2" NumberOfPoints="4">
            <Points>
                <DataArray NumberOfComponents="3" format="ascii" type="Float32">
(0 0 0) (1 0 0) (1 1 0) (0 1 0)
                </DataArray>
            </Points>
            <Polys>
                <DataArray Name="connectivity" format="ascii" type="Int32">
0 1 2 0 2 3
                </DataArray>
                <DataArray Name="offsets" format="ascii" type="Int32">
3 6
                </DataArray>
            </Polys>
            <CellData>
                <DataArray Name="region" format="ascii" type="Int32">
0 1
                </DataArray>
            </CellData>
        </Piece>
    </PolyData>
</VTKFile>
)"));
  writeFile(dir.filePath("box.vtk/featureEdges.vtp"), QByteArray(R"(<VTKFile type="PolyData">
    <PolyData>
        <Piece NumberOfPoints="2" NumberOfLines="1">
            <Points>
                <DataArray NumberOfComponents="3" format="ascii" type="Float32">
(0 0 0) (0 1 0)
                </DataArray>
            </Points>
            <Lines>
                <DataArray Name="connectivity" format="ascii" type="Int32">
0 1
                </DataArray>
                <DataArray Name="offsets" format="ascii" type="Int32">
2
                </DataArray>
            </Lines>
        </Piece>
    </PolyData>
</VTKFile>
)"));
  writeFile(dir.filePath("box.vtm"), QByteArray(R"(<VTKFile type="vtkMultiBlockDataSet" version="1.0">
    <vtkMultiBlockDataSet>
        <DataSet name="facets" file="box.vtk/facets.vtp" index="0"/>
        <DataSet name="featureEdges" file="box.vtk/featureEdges.vtp" index="1"/>
        <Block name="patches" index="2">
            <DataSet name="box" file="box.vtk/patches/missing.vtp" index="0"/>
        </Block>
    </vtkMultiBlockDataSet>
</VTKFile>
)"));

  // The patch file is absent, so the whole file is refused
  QVector<VtmPiece> pieces;
  QString error;
  EXPECT_FALSE(readVtmPieces(dir.filePath("box.vtm"), dir.path(), &pieces, &error));
  EXPECT_FALSE(error.isEmpty());

  writeFile(dir.filePath("box.vtm"), QByteArray(R"(<VTKFile type="vtkMultiBlockDataSet" version="1.0">
    <vtkMultiBlockDataSet>
        <DataSet name="facets" file="box.vtk/facets.vtp" index="0"/>
        <DataSet name="featureEdges" file="box.vtk/featureEdges.vtp" index="1"/>
    </vtkMultiBlockDataSet>
</VTKFile>
)"));
  ASSERT_TRUE(readVtmPieces(dir.filePath("box.vtm"), dir.path(), &pieces, &error)) << error.toStdString();
  ASSERT_EQ(pieces.size(), 2);
  EXPECT_EQ(pieces[0].name, QStringLiteral("facets"));
  EXPECT_FALSE(pieces[0].lines);
  EXPECT_EQ(pieces[0].pointCount(), 4);
  EXPECT_EQ(pieces[0].cellCount(), 2);
  EXPECT_EQ(pieces[0].connectivity, (QVector<int>{0, 1, 2, 0, 2, 3}));
  EXPECT_EQ(pieces[0].regions, (QVector<int>{0, 1}));
  EXPECT_FLOAT_EQ(pieces[0].points[3], 1.0f);
  EXPECT_EQ(pieces[1].name, QStringLiteral("featureEdges"));
  EXPECT_TRUE(pieces[1].lines);
  EXPECT_EQ(pieces[1].cellCount(), 1);
}

TEST(VtmReaderTest, ACellReferringToAMissingPointIsRefused) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  writeFile(dir.filePath("bad.vtp"), QByteArray(R"(<VTKFile type="PolyData"><PolyData><Piece>
<Points><DataArray NumberOfComponents="3" type="Float32">(0 0 0) (1 0 0)</DataArray></Points>
<Polys><DataArray Name="connectivity" type="Int32">0 1 5</DataArray><DataArray Name="offsets" type="Int32">3</DataArray></Polys>
</Piece></PolyData></VTKFile>)"));
  writeFile(dir.filePath("bad.vtm"), QByteArray(R"(<VTKFile><vtkMultiBlockDataSet>
<DataSet name="bad" file="bad.vtp"/></vtkMultiBlockDataSet></VTKFile>)"));
  QVector<VtmPiece> pieces;
  QString error;
  EXPECT_FALSE(readVtmPieces(dir.filePath("bad.vtm"), dir.path(), &pieces, &error));
  EXPECT_NE(error.indexOf("point 5"), -1) << error.toStdString();
}

// Each method, improveMeshQuality, and the feature edges, from the real programs
TEST(CfMeshInstallTest, EveryMethodMakesACheckedMeshAndTheMeshCanBeImproved) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_BASHRC is not set";

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });
  QVector<QStringList> featureFiles;
  QObject::connect(&workflow, &MeshWorkflow::featureEdgesReady,
                   [&](const QString &, const QStringList &files) { featureFiles << files; });

  ASSERT_TRUE(project.newProject(dir.path(), "box", "simpleFoam"));
  const QString stl = dir.filePath("box.stl");
  writeFile(stl, threePatchBox());
  ASSERT_TRUE(project.addGeometry(stl));
  workflow.setStlBounds({{"box", QVariantList{0.0, 1.0, 0.0, 1.0, 0.0, 1.0}}});
  // Coarse enough for tetMesh to finish quickly
  workflow.setCfMeshField("maxCellSize", 0.25);
  workflow.setCfMeshField("boundaryCellSize", 0.125);

  for (const char *method : {"cartesianMesh", "tetMesh", "pMesh"}) {
    workflow.setCfMeshField("method", method);
    workflow.generateCfMesh();
    ASSERT_TRUE(pumpUntil([&] { return !workflow.isBusy(); }, 300000)) << method;
    ASSERT_TRUE(errors.isEmpty()) << method << ": " << errors.join('\n').toStdString();
    EXPECT_TRUE(workflow.checkReport()["ok"].toBool()) << method;
    EXPECT_GT(workflow.checkReport()["cells"].toLongLong(), 0) << method;
  }

  // improveMeshQuality keeps the mesh and checks it again
  workflow.improveCfMesh();
  ASSERT_TRUE(pumpUntil([&] { return !workflow.isBusy(); }, 300000));
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(workflow.checkReport()["ok"].toBool());

  // Feature edges: converted by FMSToVTK, and readable by the reader that replaces VTK's
  workflow.extractFeatureEdges();
  ASSERT_TRUE(pumpUntil([&] { return !workflow.isBusy() && !featureFiles.isEmpty(); }, 300000));
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  ASSERT_EQ(featureFiles.size(), 1);
  ASSERT_EQ(featureFiles.first().size(), 1);
  QVector<VtmPiece> pieces;
  QString error;
  ASSERT_TRUE(readVtmPieces(featureFiles.first().first(), project.caseDirectory(), &pieces, &error)) << error.toStdString();
  bool hasEdges = false;
  for (const VtmPiece &piece : std::as_const(pieces))
    hasEdges = hasEdges || (piece.lines && piece.cellCount() > 0 && piece.pointCount() > 0);
  EXPECT_TRUE(hasEdges);
}

// Every block of the settings that the meshDict can take, set through the same path
// the panels use, so cfMesh has to accept each one
TEST(CfMeshInstallTest, EverySectionOfTheSettingsIsAcceptedByCfMesh) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_BASHRC is not set";

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  MeshWorkflow workflow(&project, &runner);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });

  ASSERT_TRUE(project.newProject(dir.path(), "box", "simpleFoam"));
  const QString stl = dir.filePath("box.stl");
  writeFile(stl, threePatchBox());
  ASSERT_TRUE(project.addGeometry(stl));
  workflow.setStlBounds({{"box", QVariantList{0.0, 1.0, 0.0, 1.0, 0.0, 1.0}}});
  workflow.setCfMeshField("maxCellSize", 0.25);
  workflow.setCfMeshField("boundaryCellSize", 0.125);
  workflow.setCfMeshField("boundaryCellSizeRefinementThickness", 0.1);
  workflow.setCfMeshField("localRefinement", QVariantList{QVariantMap{
      {"name", "inlet"}, {"cellSize", 0.1}, {"additionalLevels", 0}, {"refinementThickness", 0.1}}});
  workflow.setCfMeshField("patchCellSize", QVariantList{QVariantMap{
      {"name", "walls"}, {"cellSize", 0.1}, {"additionalLevels", 0}, {"refinementThickness", 0}}});
  workflow.setCfMeshField("objectRefinements", QVariantList{
      QVariantMap{{"name", "ball"}, {"type", "sphere"}, {"cellSize", 0.1}, {"additionalLevels", 0},
                  {"refinementThickness", 0.1}, {"centre", QVariantList{0.5, 0.5, 0.5}}, {"radius", 0.2}},
      QVariantMap{{"name", "ring"}, {"type", "hollowCone"}, {"additionalLevels", 1}, {"refinementThickness", 0},
                  {"p0", QVariantList{0.1, 0.1, 0.1}}, {"p1", QVariantList{0.9, 0.9, 0.9}},
                  {"radius0Inner", 0.05}, {"radius0Outer", 0.1}, {"radius1Inner", 0.05}, {"radius1Outer", 0.1}}});
  workflow.setCfMeshField("boundaryLayers.enabled", true);
  workflow.setCfMeshField("boundaryLayers.nLayers", 1);
  workflow.setCfMeshField("boundaryLayers.thicknessRatio", 1.2);
  workflow.setCfMeshField("boundaryLayers.patches", QVariantList{QVariantMap{
      {"patch", "walls"}, {"nLayers", 1}, {"thicknessRatio", 0}, {"maxFirstLayerThickness", 0}, {"allowDiscontinuity", false}}});
  workflow.setCfMeshField("anisotropicSources", QVariantList{QVariantMap{
      {"name", "stretch"}, {"type", "box"}, {"centre", QVariantList{0.5, 0.5, 0.5}},
      {"lengths", QVariantList{0.3, 0.3, 0.3}}, {"scales", QVariantList{0.5, 1, 1}}}});
  workflow.setCfMeshField("renameBoundary.patches", QVariantList{QVariantMap{
      {"patch", "inlet"}, {"newName", "in"}, {"type", "patch"}}});
  workflow.setCfMeshField("qualityLimits.maxSkewness", 4);
  ASSERT_TRUE(waitForChecks(workflow));
  ASSERT_EQ(workflow.cfMeshBlockedReason(), QString()) << workflow.cfMeshBlockedReason().toStdString();

  workflow.generateCfMesh();
  ASSERT_TRUE(pumpUntil([&] { return !workflow.isBusy(); }, 300000));
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_TRUE(workflow.checkReport()["ok"].toBool());

  // The rename took effect, so the inlet is no longer a patch of that name
  const QByteArray boundary = readFile(project.caseDirectory() + "/constant/polyMesh/boundary");
  EXPECT_TRUE(boundary.contains("in\n") || boundary.contains(" in\n")) << boundary.toStdString();
  EXPECT_FALSE(boundary.contains("inlet")) << boundary.toStdString();
  EXPECT_TRUE(boundary.contains("outlet"));
}

TEST_F(CfMeshWorkflowTest, ListsAndObjectsSetAsJsonKeepTheirItems) {
  addStl(threePatchBox());
  m_workflow.setCfMeshJson("localRefinement",
                           QStringLiteral(R"([{"name":"inlet","cellSize":0,"additionalLevels":1,"refinementThickness":0}])"));
  ASSERT_EQ(m_project.caseModel().cfMesh.localRefinement.size(), 1);
  EXPECT_EQ(m_project.caseModel().cfMesh.localRefinement[0].name, QStringLiteral("inlet"));
  EXPECT_EQ(m_project.caseModel().cfMesh.localRefinement[0].additionalLevels, 1);

  m_workflow.setCfMeshJson("objectRefinements", QStringLiteral(R"([{"name":"box1","type":"box","additionalLevels":1}])"));
  m_workflow.setCfMeshJson("objectRefinements.0.lengths", QStringLiteral("[1,2,3]"));
  ASSERT_EQ(m_project.caseModel().cfMesh.objectRefinements.size(), 1);
  EXPECT_DOUBLE_EQ(m_project.caseModel().cfMesh.objectRefinements[0].lengths[1], 2);
  m_workflow.setCfMeshJson("anisotropicSources", QStringLiteral("[]"));
  EXPECT_TRUE(m_project.caseModel().cfMesh.anisotropicSources.isEmpty());
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();

  // Not JSON: refused, and the settings stay as they were
  m_workflow.setCfMeshJson("localRefinement", QStringLiteral("[1,"));
  EXPECT_EQ(m_errors.size(), 1);
  EXPECT_EQ(m_project.caseModel().cfMesh.localRefinement.size(), 1);
}

TEST_F(CfMeshWorkflowTest, LayersStartAtTheirDefaultsAndTheFirstLayerIsAutomatic) {
  addStl(threePatchBox());
  const CfMeshLayers layers = m_project.caseModel().cfMesh.layers;
  EXPECT_EQ(layers.nLayers, 5);
  EXPECT_DOUBLE_EQ(layers.thicknessRatio, 1.1);
  EXPECT_DOUBLE_EQ(layers.maxFirstLayerThickness, 0);
  // Shown in the panel: half the size at the surface, which is 0.025 for this STL
  const QVariantMap sizes = m_workflow.cfMesh();
  EXPECT_NEAR(sizes["boundaryLayers"].toMap()["maxFirstLayerThickness"].toDouble(), 0.0125, 1e-9);
}

// Projects saved before the defaults were set hold -1 for the count and 0 for the ratio
TEST_F(CfMeshWorkflowTest, UnsetGlobalLayersBecomeTheirDefaults) {
  addStl(threePatchBox());
  m_workflow.setCfMeshField("boundaryLayers.nLayers", -1);
  m_workflow.setCfMeshField("boundaryLayers.thicknessRatio", 0);
  EXPECT_EQ(m_project.caseModel().cfMesh.layers.nLayers, 5);
  EXPECT_DOUBLE_EQ(m_project.caseModel().cfMesh.layers.thicknessRatio, 1.1);
  EXPECT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
}

// Global layers off (0), and a chosen patch with its own count: only that patch gets layers
TEST(CfMeshDictTest, PatchLayersWorkWithTheGlobalLayersOff) {
  CfMeshSettings settings;
  settings.layers.enabled = true;
  settings.layers.patchesOnly = true;
  CfMeshPatchLayers walls;
  walls.patch = "walls";
  walls.nLayers = 3;
  settings.layers.patches = {walls};
  const QString text = QString::fromUtf8(renderCfMeshDict(settings, "constant/triSurface/x.stl", 1, 0.5));
  EXPECT_NE(text.indexOf(QRegularExpression(R"(boundaryLayers\s*\{\s*nLayers\s+0;)")), -1) << text.toStdString();
  EXPECT_NE(text.indexOf(QRegularExpression(R"(patchBoundaryLayers\s*\{[^}]*walls\s*\{\s*nLayers\s+3;)")), -1)
      << text.toStdString();
}

// Layers on every wall: the chosen patches are kept in the settings but not written
TEST(CfMeshDictTest, ChosenPatchesAreNotWrittenWithLayersOnEveryWall) {
  CfMeshSettings settings;
  settings.layers.enabled = true;
  settings.layers.nLayers = 5;
  CfMeshPatchLayers walls;
  walls.patch = "walls";
  walls.nLayers = 3;
  settings.layers.patches = {walls};
  const QString text = QString::fromUtf8(renderCfMeshDict(settings, "constant/triSurface/x.stl", 1, 0.5));
  EXPECT_NE(text.indexOf(QRegularExpression(R"(boundaryLayers\s*\{\s*nLayers\s+5;)")), -1) << text.toStdString();
  EXPECT_EQ(text.indexOf("patchBoundaryLayers"), -1) << text.toStdString();
  // The choice survives a save
  EXPECT_EQ(CfMeshSettings::fromJson(settings.toJson()).layers.patches.size(), 1);
}

TEST_F(CfMeshWorkflowTest, APartPickedInTheViewIsItsPatch) {
  addStl(threePatchBox());
  QStringList picked;
  QObject::connect(&m_workflow, &MeshWorkflow::cfMeshPatchPicked,
                   [&](const QString &target, const QString &patch) { picked << target + "=" + patch; });

  // Nothing is picked until a list asks for it
  m_workflow.pickCfMeshPart("box", "inlet");
  EXPECT_TRUE(picked.isEmpty());

  m_workflow.setCfMeshPickTarget("localRefinement");
  m_workflow.pickCfMeshPart("box", "inlet");
  EXPECT_EQ(picked, QStringList{"localRefinement=inlet"});

  // A part of an STL with patches made with Create Patch is in that patch
  m_project.setStlPatches("box", {StlPatch{"walls", "wall", {"outlet", "walls"}, false}});
  EXPECT_EQ(m_workflow.cfMeshPatchOf("box", "outlet"), QStringLiteral("walls"));
  EXPECT_EQ(m_workflow.cfMeshPatchOf("box", "inlet"), QStringLiteral("inlet"));
}
