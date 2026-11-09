#include "FakeFoamInstall.h"
#include "ProjectManager.h"
#include "cfdengine/FluidDomain.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/MeshWorkflow.h"
#include "cfdengine/StlFile.h"
#include "cfdengine/history/History.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextStream>

#include <cmath>

#include <gtest/gtest.h>

namespace {

constexpr double kPi = 3.14159265358979323846;

// A thick-walled pipe along z as a closed ASCII STL, its normals out of the solid: the
// bore's wall faces the axis, so the fluid is the bore, open at both ends
struct Pipe {
  double inner = 0.01;
  double outer = 0.02;
  double length = 0.1;
  int segments = 32;

  // The bore's cross-section is a polygon of this area
  double boreVolume() const { return 0.5 * segments * inner * inner * std::sin(2 * kPi / segments) * length; }

  void write(const QString &path) const {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Text));
    QTextStream out(&file);
    out.setRealNumberPrecision(12);
    const auto point = [&](double radius, int i, double z) {
      const double angle = 2 * kPi * (i % segments) / segments;
      return std::array<double, 3>{radius * std::cos(angle), radius * std::sin(angle), z};
    };
    out << "solid pipe\n";
    const auto triangle = [&](const std::array<double, 3> &a, const std::array<double, 3> &b, const std::array<double, 3> &c) {
      out << "facet normal 0 0 0\nouter loop\n";
      for (const auto &p : {a, b, c})
        out << "vertex " << p[0] << ' ' << p[1] << ' ' << p[2] << '\n';
      out << "endloop\nendfacet\n";
    };
    for (int i = 0; i < segments; ++i) {
      // Outside, facing out
      triangle(point(outer, i, 0), point(outer, i + 1, 0), point(outer, i + 1, length));
      triangle(point(outer, i, 0), point(outer, i + 1, length), point(outer, i, length));
      // The bore, facing the axis
      triangle(point(inner, i, 0), point(inner, i + 1, length), point(inner, i + 1, 0));
      triangle(point(inner, i, 0), point(inner, i, length), point(inner, i + 1, length));
      // The ends, facing -z and +z
      triangle(point(inner, i, 0), point(outer, i + 1, 0), point(outer, i, 0));
      triangle(point(inner, i, 0), point(inner, i + 1, 0), point(outer, i + 1, 0));
      triangle(point(inner, i, length), point(outer, i, length), point(outer, i + 1, length));
      triangle(point(inner, i, length), point(outer, i + 1, length), point(inner, i + 1, length));
    }
    out << "endsolid pipe\n";
  }

  FluidDomainRequest request(const QString &input, const QString &outputDir) const {
    FluidDomainRequest request;
    request.input = input;
    request.outputDir = outputDir;
    // Just off the bore's wall, as a click on it puts the point
    request.seed = {inner * 0.95, 0, length / 2};
    request.openings = {{QStringLiteral("inlet"), {inner, 0, 0}}, {QStringLiteral("outlet"), {0, inner, length}}};
    return request;
  }
};

} // namespace

TEST(FluidDomainTest, RequestsAreCheckedBeforeRunning) {
  FluidDomainRequest request = Pipe().request("part.stl", "out");
  if (!fluidDomainAvailable()) {
    EXPECT_TRUE(fluidDomainRequestProblem(request).contains("without fluidx"));
    return;
  }
  EXPECT_TRUE(fluidDomainRequestProblem(request).isEmpty());

  FluidDomainRequest none = request;
  none.openings.clear();
  EXPECT_TRUE(fluidDomainRequestProblem(none).contains("at least one opening"));

  FluidDomainRequest twice = request;
  twice.openings[1].name = "inlet";
  EXPECT_TRUE(fluidDomainRequestProblem(twice).contains("Two openings are called inlet"));

  FluidDomainRequest walls = request;
  walls.openings[0].name = "walls";
  EXPECT_TRUE(fluidDomainRequestProblem(walls).contains("walls' name"));

  FluidDomainRequest spaced = request;
  spaced.openings[0].name = "main inlet";
  EXPECT_TRUE(fluidDomainRequestProblem(spaced).contains("cannot name a patch"));

  FluidDomainRequest cap = request;
  cap.cap = "lid";
  EXPECT_TRUE(fluidDomainRequestProblem(cap).contains("Unknown cap"));

  FluidDomainRequest angle = request;
  angle.featureAngle = 0;
  EXPECT_FALSE(fluidDomainRequestProblem(angle).isEmpty());

  // Found rather than picked
  FluidDomainRequest found = none;
  found.autoOpenings = true;
  EXPECT_TRUE(fluidDomainRequestProblem(found).isEmpty());

  // A disc leaves the surface open, which only snappy's mode accepts
  FluidDomainRequest disc = request;
  disc.cap = "disc";
  EXPECT_TRUE(fluidDomainRequestProblem(disc).contains("snappyHexMesh mode"));
  disc.mode = "snappy";
  EXPECT_TRUE(fluidDomainRequestProblem(disc).isEmpty());
  disc.mode = "loose";
  EXPECT_TRUE(fluidDomainRequestProblem(disc).contains("Unknown mode"));

  FluidDomainRequest tolerance = request;
  tolerance.planarTolerance = -1;
  EXPECT_FALSE(fluidDomainRequestProblem(tolerance).isEmpty());

  // Nothing runs, and the reason comes back
  const FluidDomainResult result = extractFluidDomain(none);
  EXPECT_FALSE(result.ok);
  ASSERT_EQ(result.errors.size(), 1);
}

TEST(FluidDomainTest, ThePipesBoreBecomesAClosedSurfaceWithItsOpeningsNamed) {
  if (!fluidDomainAvailable())
    GTEST_SKIP() << "built without fluidx";
  QTemporaryDir dir;
  const Pipe pipe;
  const QString input = dir.filePath("pipe.stl");
  pipe.write(input);

  const FluidDomainResult result = extractFluidDomain(pipe.request(input, dir.filePath("out")));
  ASSERT_TRUE(result.ok) << result.errors.join('\n').toStdString();
  EXPECT_TRUE(result.errors.isEmpty());
  EXPECT_TRUE(result.watertight);
  EXPECT_NEAR(result.volume, pipe.boreVolume(), 1e-6 * pipe.boreVolume());
  EXPECT_EQ(result.wallTriangles, 2 * pipe.segments);

  // The caps of a flat rim are flat
  ASSERT_EQ(result.openings.size(), 2);
  QStringList names;
  for (const QVariant &opening : result.openings) {
    names << opening.toMap().value("name").toString();
    EXPECT_EQ(opening.toMap().value("cap").toString(), "planar");
  }
  names.sort();
  EXPECT_EQ(names, QStringList({"inlet", "outlet"}));

  // Deep in the bore for snappyHexMesh, away from the caps a background cell may share:
  // halfway from a cap to the wall opposite, which here is the other cap
  ASSERT_TRUE(result.hasLocation);
  EXPECT_NEAR(std::hypot(result.location[0], result.location[1]), 0, 1e-9);
  EXPECT_NEAR(result.location[2], pipe.length / 2, 1e-6);

  // One solid of walls and one per opening, closed together, as the patches of a mesh
  ASSERT_TRUE(QFile::exists(result.stlFile));
  QStringList parts = stlPartNames(result.stlFile);
  parts.sort();
  EXPECT_EQ(parts, QStringList({"inlet", "outlet", "walls"}));
  EXPECT_TRUE(stlClosure(result.stlFile).closed());
}

TEST(FluidDomainTest, ARimPointAwayFromAnyRimIsReported) {
  if (!fluidDomainAvailable())
    GTEST_SKIP() << "built without fluidx";
  QTemporaryDir dir;
  const Pipe pipe;
  const QString input = dir.filePath("pipe.stl");
  pipe.write(input);
  FluidDomainRequest request = pipe.request(input, dir.filePath("out"));
  request.openings[1].point = {0, 1, pipe.length / 2};

  const FluidDomainResult result = extractFluidDomain(request);
  EXPECT_FALSE(result.ok);
  ASSERT_FALSE(result.errors.isEmpty());
  EXPECT_TRUE(result.errors.join(' ').contains("outlet")) << result.errors.join('\n').toStdString();
  EXPECT_FALSE(QFile::exists(dir.filePath("out/fluid.stl")));
}

TEST(FluidDomainTest, WithNoRimsTheOpeningsAreFoundAsSuggestions) {
  if (!fluidDomainAvailable())
    GTEST_SKIP() << "built without fluidx";
  QTemporaryDir dir;
  const Pipe pipe;
  const QString input = dir.filePath("pipe.stl");
  pipe.write(input);
  FluidDomainRequest request = pipe.request(input, dir.filePath("out"));
  request.openings.clear();
  request.autoOpenings = true;

  const FluidDomainResult result = extractFluidDomain(request);
  ASSERT_TRUE(result.ok) << result.errors.join('\n').toStdString();
  EXPECT_NEAR(result.volume, pipe.boreVolume(), 1e-6 * pipe.boreVolume());
  ASSERT_EQ(result.openings.size(), 2);
  QStringList names;
  for (const QVariant &opening : result.openings) {
    const QVariantMap map = opening.toMap();
    EXPECT_TRUE(map.value("suggested").toBool());
    names << map.value("name").toString();
  }
  names.sort();
  EXPECT_EQ(names, QStringList({"opening_0", "opening_1"}));
  // Each is a suggestion already, without a warning to say it was not picked
  EXPECT_TRUE(result.warnings.isEmpty()) << result.warnings.join('\n').toStdString();
  EXPECT_TRUE(stlClosure(result.stlFile).closed());
}

TEST(FluidDomainTest, SnappyModeAllowsADiscOverEachOpening) {
  if (!fluidDomainAvailable())
    GTEST_SKIP() << "built without fluidx";
  QTemporaryDir dir;
  const Pipe pipe;
  const QString input = dir.filePath("pipe.stl");
  pipe.write(input);
  FluidDomainRequest request = pipe.request(input, dir.filePath("out"));
  request.mode = "snappy";
  request.cap = "disc";

  const FluidDomainResult result = extractFluidDomain(request);
  ASSERT_TRUE(result.ok) << result.errors.join('\n').toStdString();
  for (const QVariant &opening : result.openings) {
    EXPECT_EQ(opening.toMap().value("cap").toString(), "disc");
    EXPECT_FALSE(opening.toMap().value("suggested").toBool());
  }
}

class FluidDomainWorkflowTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_dir.isValid());
    ASSERT_TRUE(m_project.newProject(m_dir.path(), "valve", "simpleFoam"));
    const QString source = m_dir.filePath("pipe.stl");
    m_pipe.write(source);
    ASSERT_TRUE(m_project.addGeometry(source));
    m_workflow.setStlBounds({{"pipe", QVariantList{-0.02, 0.02, -0.02, 0.02, 0, 0.1}}});
    QObject::connect(&m_workflow, &MeshWorkflow::errorOccurred, [this](const QString &message) { m_errors << message; });
    QObject::connect(&m_workflow, &MeshWorkflow::fluidDomainExtracted,
                     [this](const QString &, const QString &newId, const QString &path, bool removed, const QVariantMap &result) {
                       m_finished = true;
                       m_newId = newId;
                       m_path = path;
                       m_removed = removed;
                       m_result = result;
                     });
  }

  QVariantMap settings() const {
    return {{"seed", QVariantList{m_pipe.inner * 0.95, 0, m_pipe.length / 2}},
            {"openings", QVariantList{QVariantMap{{"name", "inlet"}, {"point", QVariantList{m_pipe.inner, 0, 0}}},
                                      QVariantMap{{"name", "outlet"}, {"point", QVariantList{0, m_pipe.inner, m_pipe.length}}}}},
            {"name", "pipe_fluid"},
            {"cap", "auto"},
            {"featureAngle", 30},
            {"removePart", true},
            {"useLocation", true}};
  }

  QTemporaryDir m_dir;
  Pipe m_pipe;
  ProjectManager m_project;
  FoamJobRunner m_runner;
  MeshWorkflow m_workflow{&m_project, &m_runner};
  QStringList m_errors;
  bool m_finished = false;
  QString m_newId;
  QString m_path;
  bool m_removed = false;
  QVariantMap m_result;
};

TEST_F(FluidDomainWorkflowTest, TheFluidDomainJoinsTheProjectInPlaceOfThePart) {
  if (!m_workflow.fluidDomainAvailable())
    GTEST_SKIP() << "built without fluidx";
  m_workflow.extractFluidDomain("pipe", settings());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_TRUE(m_workflow.isBusy());
  ASSERT_TRUE(pumpUntil([this] { return m_finished; }, 30000));
  EXPECT_FALSE(m_workflow.isBusy());
  ASSERT_TRUE(m_result.value("ok").toBool()) << m_result.value("errors").toStringList().join('\n').toStdString();

  EXPECT_EQ(m_newId, "pipe_fluid");
  EXPECT_TRUE(m_removed);
  EXPECT_EQ(QFileInfo(m_path).fileName(), "pipe_fluid.stl");
  EXPECT_EQ(QFileInfo(m_path).dir().dirName(), "geometry");
  ASSERT_EQ(m_project.geometryFiles().size(), 1);
  EXPECT_EQ(m_project.geometryFiles().first(), m_path);
  // The part's file stays, unlisted
  EXPECT_TRUE(QFile::exists(QFileInfo(m_path).dir().filePath("pipe.stl")));
  EXPECT_TRUE(stlClosure(m_path).closed());

  // snappyHexMesh meshes the inside, from the point extraction found
  const SnappySettings &snappy = m_project.caseModel().snappy;
  EXPECT_TRUE(snappy.hasLocation);
  const QVariantList location = m_result.value("location").toList();
  ASSERT_EQ(location.size(), 3);
  for (int axis = 0; axis < 3; ++axis)
    EXPECT_DOUBLE_EQ(snappy.location[axis], location[axis].toDouble());

  // Once the view reports the new STL, the domain fits it, and the location moves off
  // its cells' faces: the pipe's axis is the middle of the domain, where one is
  m_workflow.setStlBounds({{"pipe_fluid", QVariantList{-0.01, 0.01, -0.01, 0.01, 0, 0.1}}});
  EXPECT_EQ(m_workflow.selectedStl(), "pipe_fluid");
  const BlockMeshSettings &domain = m_project.caseModel().blockMesh;
  EXPECT_LT(domain.max[0], 0.02);
  for (int axis = 0; axis < 3; ++axis) {
    const double cell = (domain.max[axis] - domain.min[axis]) / domain.cells[axis];
    const double moved = m_project.caseModel().snappy.location[axis];
    EXPECT_LE(std::abs(moved - location[axis].toDouble()), cell / 16 + 1e-12) << axis;
    const double eighths = (moved - domain.min[axis]) / (cell / 8);
    EXPECT_GT(std::abs(eighths - std::round(eighths)), 0.1) << axis;
  }
}

TEST_F(FluidDomainWorkflowTest, KeepingThePartAndFailuresLeaveTheProjectAsItWas) {
  if (!m_workflow.fluidDomainAvailable())
    GTEST_SKIP() << "built without fluidx";
  // Refused before anything runs
  QVariantMap sameName = settings();
  sameName["name"] = "pipe";
  m_workflow.extractFluidDomain("pipe", sameName);
  QVariantMap noSeed = settings();
  noSeed.remove("seed");
  m_workflow.extractFluidDomain("pipe", noSeed);
  m_workflow.extractFluidDomain("missing", settings());
  EXPECT_EQ(m_errors.size(), 3);
  EXPECT_FALSE(m_workflow.isBusy());
  m_errors.clear();

  // An opening that is not one fails in the extraction
  QVariantMap wrong = settings();
  QVariantList openings = wrong["openings"].toList();
  openings[1] = QVariantMap{{"name", "outlet"}, {"point", QVariantList{0, 1, 0.05}}};
  wrong["openings"] = openings;
  m_workflow.extractFluidDomain("pipe", wrong);
  ASSERT_TRUE(pumpUntil([this] { return m_finished; }, 30000));
  EXPECT_FALSE(m_result.value("ok").toBool());
  EXPECT_TRUE(m_newId.isEmpty());
  EXPECT_EQ(m_project.geometryFiles().size(), 1);
  EXPECT_FALSE(m_project.caseModel().snappy.hasLocation);

  // Kept, the part stays listed beside its fluid
  m_finished = false;
  QVariantMap keep = settings();
  keep["removePart"] = false;
  keep["useLocation"] = false;
  m_workflow.extractFluidDomain("pipe", keep);
  ASSERT_TRUE(pumpUntil([this] { return m_finished; }, 30000));
  ASSERT_TRUE(m_result.value("ok").toBool());
  EXPECT_FALSE(m_removed);
  EXPECT_EQ(m_project.geometryFiles().size(), 2);
  EXPECT_FALSE(m_project.caseModel().snappy.hasLocation);
  EXPECT_TRUE(m_errors.isEmpty());
}

// Undone, the part is back with its patches and the location in mesh as before, and
// the settings it ran with are given back to run again
TEST_F(FluidDomainWorkflowTest, UndoingAnExtractionBringsThePartBack) {
  if (!m_workflow.fluidDomainAvailable())
    GTEST_SKIP() << "built without fluidx";
  History history(&m_project, &m_runner);
  m_workflow.setHistory(&history);
  QObject::connect(&history, &History::undone, &m_workflow, &MeshWorkflow::reloadAfterUndo);
  QVariantMap undone;
  QObject::connect(&history, &History::undone, [&](const QVariantMap &operation) { undone = operation; });
  const bool hadLocation = m_project.caseModel().snappy.hasLocation;

  m_workflow.extractFluidDomain("pipe", settings());
  ASSERT_TRUE(pumpUntil([this] { return m_finished; }, 30000));
  ASSERT_TRUE(m_result.value("ok").toBool());
  EXPECT_EQ(history.undoLabel(), QStringLiteral("Extract the fluid domain of pipe"));

  ASSERT_TRUE(history.undo());
  ASSERT_EQ(m_project.geometryFiles().size(), 1);
  EXPECT_EQ(QFileInfo(m_project.geometryFiles().first()).completeBaseName(), QStringLiteral("pipe"));
  EXPECT_FALSE(QFile::exists(m_path));
  EXPECT_EQ(m_project.caseModel().snappy.hasLocation, hadLocation);
  EXPECT_EQ(undone["tool"].toString(), QStringLiteral("fluid-domain"));
  const QVariantMap params = undone["params"].toMap();
  EXPECT_EQ(params["id"].toString(), QStringLiteral("pipe"));
  EXPECT_EQ(params["settings"].toMap()["openings"].toList().size(), 2);
  EXPECT_FALSE(history.canUndo());
}
