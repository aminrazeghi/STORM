// Geometry's Fluid Domain on a STEP part, with fluidx (third-party/fluidx) and real
// OpenCASCADE: what STORM saves of a fluid, the STL meshing gets from it, and the project's
// CAD items. The part is fluidx's rect_slot sample: a block with a 30 x 10 mm rectangular
// inlet slot, a chamber, and a round outlet (data/cad/rect_slot.step).
#include "FakeFoamInstall.h"
#include "ProjectManager.h"
#include "cfdengine/FluidDomain.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/GeometryConverter.h"
#include "cfdengine/MeshWorkflow.h"
#include "cfdengine/StlFile.h"
#include "cfdengine/history/History.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#ifndef STORM_HAS_FLUIDX

TEST(FluidDomainTest, ThisBuildSaysItHasNoFluidDomain) { EXPECT_FALSE(fluidDomainAvailable()); }

#else

#include <fluidx/fluidx.hpp>

namespace {

const QString kRectSlot = QStringLiteral(STORM_TEST_CAD_DIR "/rect_slot.step");
// The chamber, the slot, and the outlet bore, as fluidx's own test has it
const double kRectSlotVolume = 39.5 * 30 * 10 + 40 * 40 * 30 + M_PI * 64 * 14.5;

// The slot's plug, a cylinder whose radius covers its half-diagonal, and the fluid with it
fluidx::Result extractRectSlot() {
  const fluidx::Model model = fluidx::Model::load(kRectSlot.toStdString());
  fluidx::Job job;
  job.cad = kRectSlot.toStdString();
  job.extra_plugs.push_back(fluidx::Plug{{-59.5, 0, 0}, {-1, 0, 0}, 17.0, 5.5});
  const auto openings = fluidx::jobOpenings(model, job);
  return fluidx::extract(model, job, openings);
}

} // namespace

TEST(FluidDomainTest, TheFluidAndEachPortAreSavedWithAPointInsideInMetres) {
  const fluidx::Result result = extractRectSlot();
  ASSERT_EQ(result.regions.size(), 1u);
  EXPECT_NEAR(result.fluid_volume, kRectSlotVolume, 1e-6);

  QTemporaryDir dir;
  SavedFluidDomain saved;
  QString error;
  ASSERT_TRUE(saveFluidDomain(result, dir.path(), "slot_fluid", &saved, &error)) << error.toStdString();
  EXPECT_TRUE(QFile::exists(dir.filePath("slot_fluid.step")));
  // The round outlet found, and the slot's plug
  EXPECT_EQ(saved.ports, QStringList({"port_0", "port_1"}));
  for (const QString &port : saved.ports)
    EXPECT_TRUE(QFile::exists(dir.filePath("ports/" + port + ".step"))) << port.toStdString();

  // Inside the chamber or a bore, which the part's bounds hold: 0.1 m across at most
  ASSERT_TRUE(saved.hasLocation);
  std::array<double, 3> inMillimetres{};
  ASSERT_TRUE(pointInsideFluid(result, &inMillimetres));
  for (int axis = 0; axis < 3; ++axis) {
    EXPECT_NEAR(saved.location[size_t(axis)], inMillimetres[size_t(axis)] * 0.001, 1e-12);
    EXPECT_LT(std::abs(saved.location[size_t(axis)]), 0.1);
  }
}

TEST(FluidDomainTest, NothingKeptIsNothingToSave) {
  fluidx::Result result = extractRectSlot();
  fluidx::keepRegions(result, fluidx::KeepMode::Ids, {});
  QTemporaryDir dir;
  SavedFluidDomain saved;
  QString error;
  EXPECT_FALSE(saveFluidDomain(result, dir.path(), "slot_fluid", &saved, &error));
  EXPECT_FALSE(error.isEmpty());
}

TEST(FluidDomainTest, TheFluidsStlHasItsWallsAndEachPortAsSolidsAndIsClosed) {
  const fluidx::Result result = extractRectSlot();
  QTemporaryDir dir;
  SavedFluidDomain saved;
  QString error;
  ASSERT_TRUE(saveFluidDomain(result, dir.path(), "slot_fluid", &saved, &error));

  const QString stl = dir.filePath("slot_fluid.stl");
  const GeometryConverter::Result converted = GeometryConverter::fluidToStl(
      dir.filePath("slot_fluid.step"), {dir.filePath("ports/port_0.step"), dir.filePath("ports/port_1.step")}, stl);
  ASSERT_TRUE(converted.error.isEmpty()) << converted.error.toStdString();
  EXPECT_TRUE(converted.inMetres);
  EXPECT_EQ(converted.parts, QStringList({"walls", "port_0", "port_1"}));
  EXPECT_EQ(stlPartNames(stl), QStringList({"walls", "port_0", "port_1"}));
  const StlClosure closure = stlClosure(stl);
  EXPECT_TRUE(closure.closed()) << closure.openEdges << " open, " << closure.nonManifoldEdges << " non-manifold, "
                                << closure.misorientedEdges << " misoriented edges";
  // Metres: the part is about 0.1 m long
  std::array<double, 3> low{}, high{};
  ASSERT_TRUE(stlBounds(stl, low, high));
  EXPECT_GT(high[0] - low[0], 0.05);
  EXPECT_LT(high[0] - low[0], 0.2);
  EXPECT_TRUE(stlContains(stl, saved.location));
}

TEST(FluidDomainTest, AFluidWithoutPortsIsAllWalls) {
  const fluidx::Result result = extractRectSlot();
  QTemporaryDir dir;
  SavedFluidDomain saved;
  QString error;
  ASSERT_TRUE(saveFluidDomain(result, dir.path(), "slot_fluid", &saved, &error));
  const GeometryConverter::Result converted =
      GeometryConverter::fluidToStl(dir.filePath("slot_fluid.step"), {}, dir.filePath("all.stl"));
  ASSERT_TRUE(converted.error.isEmpty()) << converted.error.toStdString();
  EXPECT_EQ(converted.parts, QStringList({"walls"}));
}

class FluidDomainProjectTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_dir.isValid());
    m_runner.setFoamBashrc(m_install.bashrc());
    m_workflow.setHistory(&m_history);
    m_project.setHistory(&m_history);
    ASSERT_TRUE(m_project.newProject(m_dir.path(), "valve", "simpleFoam"));
    QObject::connect(&m_workflow, &MeshWorkflow::errorOccurred, [this](const QString &message) { m_errors << message; });
    QObject::connect(&m_workflow, &MeshWorkflow::cadConverted, [this](const QStringList &paths) { m_converted << paths; });
  }

  // Converts and waits for it, which reads STEP and writes STL on a worker
  bool convert(const QStringList &ids, const QVariantMap &options = {}) {
    m_workflow.convertCad(ids, options);
    return pumpUntil([&] { return !m_converted.isEmpty(); }, 60000);
  }

  // The slot's fluid, saved where addFluidDomain takes it from
  CadItem saveFluid(QTemporaryDir &staging) {
    SavedFluidDomain saved;
    QString error;
    EXPECT_TRUE(saveFluidDomain(extractRectSlot(), staging.path(), "rect_slot_fluid", &saved, &error));
    CadItem fluid;
    fluid.id = "rect_slot_fluid";
    fluid.kind = "fluid";
    fluid.source = "rect_slot";
    fluid.ports = saved.ports;
    fluid.hasLocation = saved.hasLocation;
    fluid.location = saved.location;
    fluid.job = QJsonObject{{"keep", "largest"}};
    return fluid;
  }

  QTemporaryDir m_dir;
  FakeFoamInstall m_install;
  ProjectManager m_project;
  FoamJobRunner m_runner;
  History m_history{&m_project, &m_runner};
  MeshWorkflow m_workflow{&m_project, &m_runner};
  QStringList m_errors;
  QList<QStringList> m_converted;
};

TEST_F(FluidDomainProjectTest, AStepPartIsKeptAsCadUntilItIsConverted) {
  ASSERT_TRUE(m_project.importCad(kRectSlot));
  EXPECT_TRUE(QFile::exists(m_project.projectDirectory() + "/geometry/rect_slot.step"));
  ASSERT_EQ(m_project.cadItems().size(), 1);
  const QVariantMap item = m_project.cadItems().first().toMap();
  EXPECT_EQ(item.value("kind").toString(), "part");
  EXPECT_TRUE(item.value("meshed").toBool());
  EXPECT_FALSE(item.value("converted").toBool());
  EXPECT_TRUE(m_project.geometryFiles().isEmpty());
  EXPECT_EQ(m_project.cadPendingConversion(), QStringList({"rect_slot"}));

  // Kept with the project
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  EXPECT_EQ(reopened.cadPendingConversion(), QStringList({"rect_slot"}));

  // Undone, it is gone
  ASSERT_TRUE(m_history.canUndo());
  ASSERT_TRUE(m_history.undo(false));
  EXPECT_TRUE(m_project.cadItems().isEmpty());
}

TEST_F(FluidDomainProjectTest, ConvertingAPartGivesItsStlOfItsBodiesInMetres) {
  ASSERT_TRUE(m_project.importCad(kRectSlot));
  ASSERT_TRUE(convert({"rect_slot"}));
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join("; ").toStdString();
  const QStringList paths = m_converted.first();
  ASSERT_EQ(paths.size(), 1);
  EXPECT_EQ(QFileInfo(paths.first()).fileName(), "rect_slot.stl");
  EXPECT_EQ(m_project.geometryFiles(), paths);
  EXPECT_TRUE(m_project.cadPendingConversion().isEmpty());
  // A part's bodies stay parts, as an imported STEP's
  EXPECT_FALSE(m_project.caseModel().stlPatches.contains("rect_slot"));
  std::array<double, 3> low{}, high{};
  ASSERT_TRUE(stlBounds(paths.first(), low, high));
  EXPECT_LT(high[0] - low[0], 0.2);
}

TEST_F(FluidDomainProjectTest, AFluidStandsInForItsPartAndBecomesAnStlWithItsPortsAsPatches) {
  ASSERT_TRUE(m_project.importCad(kRectSlot));
  QTemporaryDir staging;
  QString error;
  ASSERT_TRUE(m_project.addFluidDomain(saveFluid(staging), staging.path(), &error)) << error.toStdString();
  EXPECT_TRUE(QFile::exists(m_project.projectDirectory() + "/geometry/rect_slot_fluid.step"));
  EXPECT_TRUE(QFile::exists(m_project.projectDirectory() + "/geometry/rect_slot_fluid_ports/port_1.step"));
  // The part is not meshed now; the fluid is
  EXPECT_EQ(m_project.cadPendingConversion(), QStringList({"rect_slot_fluid"}));
  ASSERT_NE(m_project.cadItem("rect_slot"), nullptr);
  EXPECT_FALSE(m_project.cadItem("rect_slot")->meshed);
  EXPECT_EQ(m_project.cadItem("rect_slot_fluid")->job.value("keep").toString(), "largest");

  ASSERT_TRUE(convert(m_project.cadPendingConversion(), {{"deviation", 0.05}, {"deviationUnit", "%"}, {"angle", 15}}));
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join("; ").toStdString();
  const QString stl = m_project.projectDirectory() + "/geometry/rect_slot_fluid.stl";
  EXPECT_EQ(m_converted.first(), QStringList({stl}));
  EXPECT_TRUE(stlClosure(stl).closed());
  // Walls and each port, named as patches
  const auto patches = m_project.caseModel().stlPatches.value("rect_slot_fluid");
  ASSERT_EQ(patches.size(), 3);
  EXPECT_EQ(patches[0].name, "walls");
  EXPECT_EQ(patches[0].type, "wall");
  EXPECT_EQ(patches[1].name, "port_0");
  EXPECT_EQ(patches[1].type, "patch");
  EXPECT_EQ(patches[2].parts, QStringList({"port_1"}));
  // Its point inside is where snappyHexMesh keeps the mesh
  const SnappySettings &snappy = m_project.caseModel().snappy;
  ASSERT_TRUE(snappy.hasLocation);
  EXPECT_EQ(snappy.location, m_project.cadItem("rect_slot_fluid")->location);
  EXPECT_TRUE(m_project.cadPendingConversion().isEmpty());

  // Extracted again, it is stale until converted again
  QFile step(m_project.projectDirectory() + "/geometry/rect_slot_fluid.step");
  ASSERT_TRUE(step.open(QIODevice::Append));
  step.write("\n");
  step.close();
  EXPECT_EQ(m_project.cadPendingConversion(), QStringList({"rect_slot_fluid"}));

  // Undoing the conversion takes the STL and its patches away
  ASSERT_TRUE(m_history.undo(false));
  EXPECT_TRUE(m_project.geometryFiles().isEmpty());
  EXPECT_FALSE(m_project.caseModel().stlPatches.contains("rect_slot_fluid"));
  // And undoing the extraction gives the part back to meshing
  ASSERT_TRUE(m_history.undo(false));
  EXPECT_EQ(m_project.cadItem("rect_slot_fluid"), nullptr);
  EXPECT_TRUE(m_project.cadItem("rect_slot")->meshed);
  EXPECT_FALSE(QFile::exists(m_project.projectDirectory() + "/geometry/rect_slot_fluid.step"));
}

TEST_F(FluidDomainProjectTest, APartsStlIsSuppressedWithItAndWhenItsFluidStandsInForIt) {
  ASSERT_TRUE(m_project.importCad(kRectSlot));
  ASSERT_TRUE(convert({"rect_slot"}));
  ASSERT_EQ(m_project.meshedGeometryFiles().size(), 1);
  // Suppressing the part suppresses the STL it became, which has its id
  m_project.setSuppressed("rect_slot", true);
  EXPECT_FALSE(m_project.cadItem("rect_slot")->meshed);
  EXPECT_EQ(m_project.suppressed(), QStringList({"rect_slot"}));
  EXPECT_TRUE(m_project.meshedGeometryFiles().isEmpty());
  EXPECT_EQ(m_project.geometryFiles().size(), 1);
  m_project.setSuppressed("rect_slot", false);
  EXPECT_EQ(m_project.meshedGeometryFiles().size(), 1);
  // Its fluid suppresses it too
  QTemporaryDir staging;
  QString error;
  ASSERT_TRUE(m_project.addFluidDomain(saveFluid(staging), staging.path(), &error)) << error.toStdString();
  EXPECT_TRUE(m_project.isSuppressed("rect_slot"));
  EXPECT_FALSE(m_project.isSuppressed("rect_slot_fluid"));
  EXPECT_TRUE(m_project.meshedGeometryFiles().isEmpty());
}

TEST_F(FluidDomainProjectTest, AFluidCutByAPlaneKeepsItsPortsAndItsCutBecomesASymmetryPort) {
  ASSERT_TRUE(m_project.importCad(kRectSlot));
  QTemporaryDir staging;
  QString error;
  ASSERT_TRUE(m_project.addFluidDomain(saveFluid(staging), staging.path(), &error)) << error.toStdString();
  QString added;
  QObject::connect(&m_workflow, &MeshWorkflow::geometrySplit, [&](const QString &id, const QString &) { added = id; });
  // The slot's middle plane, y = 0, keeping +y
  m_workflow.splitGeometry("rect_slot_fluid", "cad", {0, 0, 0}, {0, 1, 0}, "symmetry");
  ASSERT_TRUE(pumpUntil([&] { return !m_workflow.isBusy(); }, 60000));
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join("; ").toStdString();
  ASSERT_EQ(added, QStringLiteral("rect_slot_fluid_half"));
  const CadItem *half = m_project.cadItem(added);
  ASSERT_NE(half, nullptr);
  EXPECT_TRUE(half->isFluid());
  EXPECT_EQ(half->ports.size(), 3);
  EXPECT_TRUE(half->ports.last().endsWith("rect_slot_fluid_half_ports/symmetry.step"));
  ASSERT_TRUE(half->hasLocation);
  EXPECT_GT(half->location[1], 0);
  EXPECT_TRUE(m_project.isSuppressed("rect_slot_fluid"));
  EXPECT_EQ(m_project.cadPendingConversion(), QStringList({added}));

  ASSERT_TRUE(convert({added}));
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join("; ").toStdString();
  const QString stl = m_project.projectDirectory() + "/geometry/" + added + ".stl";
  EXPECT_EQ(stlPartNames(stl), QStringList({"walls", "port_0", "port_1", "symmetry"}));
  EXPECT_TRUE(stlClosure(stl).closed());
  EXPECT_TRUE(stlContains(stl, half->location));
  std::array<double, 3> low{}, high{};
  ASSERT_TRUE(stlBounds(stl, low, high));
  EXPECT_NEAR(low[1], 0, 1e-6);
  QStringList types;
  for (const StlPatch &patch : m_project.caseModel().stlPatches.value(added))
    types << patch.type;
  EXPECT_EQ(types.last(), QStringLiteral("symmetry"));

  // Undoing the conversion, then the split
  ASSERT_TRUE(m_history.undo(false));
  ASSERT_TRUE(m_history.undo(false));
  EXPECT_EQ(m_project.cadItem(added), nullptr);
  EXPECT_FALSE(m_project.isSuppressed("rect_slot_fluid"));
  EXPECT_FALSE(QFile::exists(m_project.projectDirectory() + "/geometry/" + added + ".step"));
}

TEST_F(FluidDomainProjectTest, RemovingAFluidMeshesItsPartAgain) {
  ASSERT_TRUE(m_project.importCad(kRectSlot));
  QTemporaryDir staging;
  QString error;
  ASSERT_TRUE(m_project.addFluidDomain(saveFluid(staging), staging.path(), &error));
  m_project.removeCad("rect_slot_fluid");
  EXPECT_TRUE(m_project.cadItem("rect_slot")->meshed);
  EXPECT_EQ(m_project.cadPendingConversion(), QStringList({"rect_slot"}));
}

TEST_F(FluidDomainProjectTest, AFluidCannotTakeAPartsName) {
  ASSERT_TRUE(m_project.importCad(kRectSlot));
  QTemporaryDir staging;
  CadItem fluid = saveFluid(staging);
  fluid.id = "rect_slot";
  QString error;
  EXPECT_FALSE(m_project.addFluidDomain(fluid, staging.path(), &error));
  EXPECT_FALSE(error.isEmpty());
}

#endif // STORM_HAS_FLUIDX
