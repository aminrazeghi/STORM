// Geometry's Fluid Domain on a STEP part, with fluidx (third-party/fluidx) and real
// OpenCASCADE: what STORM saves of a fluid, the STL meshing gets from it, and the project's
// CAD items. The part is fluidx's rect_slot sample: a block with a 30 x 10 mm rectangular
// inlet slot, a chamber, and a round outlet (data/cad/rect_slot.step).
#include "FakeFoamInstall.h"
#include "ProjectManager.h"
#include "cfdengine/CadOrientation.h"
#include "cfdengine/FluidDomain.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/GeometryConverter.h"
#include "cfdengine/MeshWorkflow.h"
#include "cfdengine/StlFile.h"
#include "cfdengine/solvers/scope/ScopePath.h"
#include "cfdengine/SimulationRunner.h"
#include "cfdengine/PhysicsSetup.h"
#include "cfdengine/history/History.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>

#ifdef STORM_HAS_FLUIDX
#include <BRepPrimAPI_MakeBox.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <UnitsMethods_LengthUnit.hxx>
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#endif
#include <QFile>
#include <sstream>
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

// The enclosure's back wall (x 300) has nine slots, 50 × 6 mm, which the example plugs one
// by one: one click anywhere on the wall plugs all nine as those were
TEST(FluidDomainTest, EveryOpeningOfAFaceIsPluggedAtOnce) {
  const QString file = QStringLiteral(STORM_TEST_CAD_DIR "/heatsink_enclosure.step");
  const fluidx::Model model = fluidx::Model::load(file.toStdString());
  fluidx::Job job;
  const std::vector<int> bodies = fluidx::selectBodies(model, job);
  const std::vector<fluidx::Plug> plugs = fluidx::plugsOnFace(model, bodies, {300, 10, 10}, job.settings);
  std::ostringstream listed;
  for (const auto &plug : plugs)
    listed << (plug.isBox() ? "box " : "round ") << plug.base[0] << ' ' << plug.base[1] << ' ' << plug.base[2] << ' ' << plug.width << ' '
           << plug.height << '\n';
  ASSERT_EQ(plugs.size(), 9u) << listed.str();
  std::vector<double> across;
  for (const fluidx::Plug &plug : plugs) {
    EXPECT_TRUE(plug.isBox()) << listed.str();
    // Outward, 0.5 mm inside the wall, a slot's size with a 1 mm margin each side
    EXPECT_NEAR(plug.axis[0], 1, 1e-9);
    EXPECT_NEAR(plug.base[0], 299.5, 1e-6);
    EXPECT_NEAR(plug.base[2], 50, 1e-6);
    EXPECT_NEAR(plug.width, 52, 1e-6);
    EXPECT_NEAR(plug.height, 8, 1e-6);
    across.push_back(plug.base[1]);
  }
  // Across the wall, 14 mm apart, in order, as the example's plugs
  EXPECT_TRUE(std::is_sorted(across.begin(), across.end()) || std::is_sorted(across.rbegin(), across.rend())) << listed.str();
  std::sort(across.begin(), across.end());
  for (size_t i = 0; i < across.size(); ++i)
    EXPECT_NEAR(across[i], 44 + 14.0 * double(i), 1e-6) << listed.str();

  // The front wall (x 0): its two fans' round holes
  const std::vector<fluidx::Plug> fans = fluidx::plugsOnFace(model, bodies, {0, 10, 10}, job.settings);
  std::ostringstream fanList;
  for (const auto &plug : fans)
    fanList << (plug.isBox() ? "box " : "round ") << plug.base[0] << ' ' << plug.base[1] << ' ' << plug.base[2] << ' ' << plug.radius << '\n';
  ASSERT_EQ(fans.size(), 2u) << fanList.str();
  for (const auto &plug : fans) {
    EXPECT_FALSE(plug.isBox()) << fanList.str();
    EXPECT_NEAR(plug.axis[0], -1, 1e-9);
  }
  // A face without openings says so: the side wall
  EXPECT_THROW(fluidx::plugsOnFace(model, bodies, {150, 0, 50}, job.settings), std::runtime_error);

  // With the fans found as bores, the air is sealed and is what the example's hand plugs gave
  job.extra_plugs = plugs;
  const auto openings = fluidx::jobOpenings(model, job);
  const fluidx::Result result = fluidx::extract(model, job, openings);
  EXPECT_TRUE(result.leaking_openings.empty());
  ASSERT_FALSE(result.regions.empty());
  const auto air = std::max_element(result.regions.begin(), result.regions.end(), [](const auto &a, const auto &b) { return a.volume < b.volume; });
  EXPECT_NEAR(air->volume, 4763109.3, 1.0); // in the app on Xvfb, from one click on the wall
  EXPECT_EQ(air->ports.size(), 11u);         // two fans, nine slots
}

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
  // No STL yet, for the tree to list under it
  EXPECT_TRUE(item.value("stl").toString().isEmpty());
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
  // The STL it became, by the id recorded at conversion, which the project tree lists
  // under it and draws in its place
  const QVariantMap item = m_project.cadItems().first().toMap();
  EXPECT_EQ(item.value("stl").toString(), "rect_slot");
  EXPECT_TRUE(item.value("converted").toBool());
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

// Bodies as a Part, a part each: every ticked body a part of its own under its CAD name made
// an OpenFOAM word and unique, from one read, one operation, the assembly no longer meshed
TEST_F(FluidDomainProjectTest, EachBodyBecomesAPartNamedAsInTheCad) {
  const QString step = m_dir.filePath("fins.step");
  {
    Handle(TDocStd_Document) document;
    XCAFApp_Application::GetApplication()->NewDocument("MDTV-XCAF", document);
    XCAFDoc_DocumentTool::SetLengthUnit(document, 1.0, UnitsMethods_LengthUnit_Millimeter);
    Handle(XCAFDoc_ShapeTool) tool = XCAFDoc_DocumentTool::ShapeTool(document->Main());
    const TDF_Label assembly = tool->NewShape();
    TDataStd_Name::Set(assembly, "heatsink");
    const TDF_Label base = tool->AddShape(BRepPrimAPI_MakeBox(40, 40, 3).Shape(), false);
    TDataStd_Name::Set(base, "Base plate");
    const TDF_Label fin = tool->AddShape(BRepPrimAPI_MakeBox(2, 40, 20).Shape(), false);
    TDataStd_Name::Set(fin, "Fin");
    tool->AddComponent(assembly, base, TopLoc_Location());
    for (int i = 0; i < 3; ++i) {
      gp_Trsf at;
      at.SetTranslation(gp_Vec(5 + 12 * i, 0, 3));
      tool->AddComponent(assembly, fin, TopLoc_Location(at));
    }
    tool->UpdateAssemblies();
    STEPCAFControl_Writer writer;
    ASSERT_TRUE(writer.Transfer(document));
    ASSERT_EQ(writer.Write(step.toLocal8Bit().constData()), IFSelect_RetDone);
    XCAFApp_Application::GetApplication()->Close(document);
  }
  ASSERT_TRUE(m_project.importCad(step));
  QVariantList listed;
  QObject::connect(&m_workflow, &MeshWorkflow::cadBodiesListed, [&](const QString &, const QVariantList &bodies) { listed = bodies; });
  m_workflow.listCadBodies("fins");
  ASSERT_TRUE(pumpUntil([&] { return !listed.isEmpty(); }, 60000));
  ASSERT_EQ(listed.size(), 4);
  // The base and two of the fins
  QVariantList chosen;
  QStringList fins;
  for (const QVariant &body : listed) {
    const QString name = body.toMap()["name"].toString();
    if (name.startsWith("Base") || (name.startsWith("Fin") && fins.size() < 2)) {
      chosen << body.toMap()["index"];
      if (name.startsWith("Fin"))
        fins << name;
    }
  }
  ASSERT_EQ(chosen.size(), 3);
  QStringList added;
  bool done = false;
  QObject::connect(&m_workflow, &MeshWorkflow::cadBodiesAddedApart, [&](const QStringList &names) { added = names; done = true; });
  m_workflow.addCadBodiesApart("fins", chosen, "solid");
  ASSERT_TRUE(pumpUntil([&] { return done; }, 60000));
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  ASSERT_EQ(added.size(), 3);
  EXPECT_TRUE(added.contains("Base_plate")) << added.join(' ').toStdString();
  // OpenFOAM words, each its own
  for (const QString &name : added) {
    EXPECT_FALSE(name.contains(' ')) << name.toStdString();
    EXPECT_EQ(added.count(name), 1) << name.toStdString();
    const CadItem *part = m_project.cadItem(name);
    ASSERT_NE(part, nullptr) << name.toStdString();
    EXPECT_TRUE(part->meshed);
    EXPECT_TRUE(QFile::exists(m_project.projectPath(part->file)));
    EXPECT_EQ(m_workflow.geometryRegion(name), "solid");
  }
  EXPECT_FALSE(m_project.cadItem("fins")->meshed);
  // Each file has its body alone: a fin is 2 x 40 x 20 mm
  const QString finName = added.filter("Fin").first();
  const GeometryConverter::StepBodies finBodies = GeometryConverter::listStepBodies(m_project.projectPath(m_project.cadItem(finName)->file));
  ASSERT_EQ(finBodies.bodies.size(), 1);
  EXPECT_NEAR(finBodies.bodies.first().volume, 2e-3 * 40e-3 * 20e-3, 1e-9);

  // One undo takes them all away and meshes the assembly again
  ASSERT_TRUE(m_history.undo(false));
  for (const QString &name : added)
    EXPECT_EQ(m_project.cadItem(name), nullptr) << name.toStdString();
  EXPECT_TRUE(m_project.cadItem("fins")->meshed);
}

// The bodies listed for Bodies as a Part are the view's and the tree's (fluidx's), index for
// index: a part of several solids is a body each
TEST(CadBodiesTest, StormsBodiesAreFluidxsBodiesIndexForIndex) {
  for (const QString &name : QDir(QStringLiteral(STORM_TEST_CAD_DIR)).entryList({"*.step", "*.stp"}, QDir::Files)) {
    const QString path = QStringLiteral(STORM_TEST_CAD_DIR "/") + name;
    if (QFileInfo(path).size() > 4 * 1024 * 1024)
      continue; // the globe valve: same rule, slower
    const GeometryConverter::StepBodies listed = GeometryConverter::listStepBodies(path);
    ASSERT_TRUE(listed.error.isEmpty()) << listed.error.toStdString();
    const fluidx::Model model = fluidx::Model::load(path.toStdString());
    ASSERT_EQ(size_t(listed.bodies.size()), model.bodies().size()) << name.toStdString();
    for (size_t i = 0; i < model.bodies().size(); ++i) {
      const fluidx::Body &body = model.bodies()[i];
      if (body.closed)
        EXPECT_NEAR(listed.bodies[int(i)].volume, body.volume * 1e-9, 1e-6 * body.volume * 1e-9 + 1e-12)
            << name.toStdString() << " body " << i << " " << body.name;
    }
  }
  const GeometryConverter::StepBodies hx = GeometryConverter::listStepBodies(STORM_TEST_CAD_DIR "/Shell and Tube Heat exchanger.step");
  QStringList bundle;
  for (const GeometryConverter::StepBody &body : hx.bodies)
    if (body.name.startsWith("Baffle and Tube"))
      bundle << body.name;
  EXPECT_EQ(bundle, (QStringList{"Baffle and Tube:1.1", "Baffle and Tube:1.2", "Baffle and Tube:1.3", "Baffle and Tube:1.4",
                                 "Baffle and Tube:1.5"}));
}

// A part's bolts deleted from its STEP file, and the bundle's five solids combined into one
TEST(CadBodiesTest, BodiesAreDeletedAndCombinedInTheStepFile) {
  QTemporaryDir directory;
  const QString source = STORM_TEST_CAD_DIR "/Shell and Tube Heat exchanger.step";
  const GeometryConverter::StepBodies before = GeometryConverter::listStepBodies(source);
  ASSERT_TRUE(before.error.isEmpty());
  QList<int> bolts, bundle;
  for (int i = 0; i < before.bodies.size(); ++i) {
    if (before.bodies[i].name.contains("Bolt") || before.bodies[i].name.contains("HHN") || before.bodies[i].name.contains("PW "))
      bolts << i;
    if (before.bodies[i].name.startsWith("Baffle and Tube"))
      bundle << i;
  }
  ASSERT_GT(bolts.size(), 10);
  ASSERT_EQ(bundle.size(), 5);

  const QString removed = directory.filePath("removed.step");
  const GeometryConverter::StepBodiesEdit removal = GeometryConverter::editStepBodies(source, removed, bolts, {});
  ASSERT_TRUE(removal.error.isEmpty()) << removal.error.toStdString();
  const GeometryConverter::StepBodies afterRemoval = GeometryConverter::listStepBodies(removed);
  EXPECT_EQ(afterRemoval.bodies.size(), before.bodies.size() - bolts.size());
  EXPECT_EQ(removal.bodies, afterRemoval.bodies.size());
  for (const GeometryConverter::StepBody &body : afterRemoval.bodies)
    EXPECT_FALSE(body.name.contains("Bolt")) << body.name.toStdString();
  // The others keep their names and their order
  EXPECT_EQ(afterRemoval.bodies.first().name, before.bodies.first().name);
  // fluidx reads the same bodies, under the same names: each written as a part of its own,
  // not an assembly around an unnamed SOLID
  const fluidx::Model reread = fluidx::Model::load(removed.toStdString());
  ASSERT_EQ(reread.bodies().size(), size_t(afterRemoval.bodies.size()));
  for (size_t i = 0; i < reread.bodies().size(); ++i)
    EXPECT_EQ(QString::fromStdString(reread.bodies()[i].name), afterRemoval.bodies[int(i)].name) << i;

  const QString combined = directory.filePath("combined.step");
  double volume = 0;
  for (const int index : bundle)
    volume += before.bodies[index].volume;
  const GeometryConverter::StepBodiesEdit union_ = GeometryConverter::editStepBodies(source, combined, {}, bundle, "Bundle");
  ASSERT_TRUE(union_.error.isEmpty()) << union_.error.toStdString();
  EXPECT_EQ(union_.pieces, 1);
  const GeometryConverter::StepBodies afterUnion = GeometryConverter::listStepBodies(combined);
  ASSERT_EQ(afterUnion.bodies.size(), before.bodies.size() - 4);
  // Where the first of them was, its volume theirs less where the rods sit in the tubes
  const GeometryConverter::StepBody &bundleBody = afterUnion.bodies[bundle.first()];
  EXPECT_EQ(bundleBody.name, "Bundle");
  EXPECT_LE(bundleBody.volume, volume * (1 + 1e-6));
  EXPECT_GT(bundleBody.volume, 0.5 * volume);

  // Unnamed, the solids of one part are named as the part
  const GeometryConverter::StepBodiesEdit unnamed = GeometryConverter::editStepBodies(source, combined, {}, bundle);
  ASSERT_TRUE(unnamed.error.isEmpty()) << unnamed.error.toStdString();
  EXPECT_EQ(GeometryConverter::listStepBodies(combined).bodies[bundle.first()].name, "Baffle and Tube:1");

  // One body is not a union, and nothing may be left
  EXPECT_FALSE(GeometryConverter::editStepBodies(source, combined, {}, {bundle.first()}).error.isEmpty());
  QList<int> all;
  for (int i = 0; i < before.bodies.size(); ++i)
    all << i;
  EXPECT_FALSE(GeometryConverter::editStepBodies(source, removed, all, {}).error.isEmpty());
}

TEST_F(FluidDomainProjectTest, DeletingAndCombiningBodiesEditsThePartsStepAndIsUndone) {
  const QString step = m_dir.filePath("plates.step");
  {
    Handle(TDocStd_Document) document;
    XCAFApp_Application::GetApplication()->NewDocument("MDTV-XCAF", document);
    XCAFDoc_DocumentTool::SetLengthUnit(document, 1.0, UnitsMethods_LengthUnit_Millimeter);
    Handle(XCAFDoc_ShapeTool) tool = XCAFDoc_DocumentTool::ShapeTool(document->Main());
    // Three plates stacked, touching, and a bolt apart
    for (int i = 0; i < 3; ++i) {
      gp_Trsf at;
      at.SetTranslation(gp_Vec(0, 0, 10 * i));
      const TDF_Label plate = tool->AddShape(BRepPrimAPI_MakeBox(40, 40, 10).Shape().Moved(TopLoc_Location(at)), false);
      TDataStd_Name::Set(plate, TCollection_ExtendedString(("Plate " + std::to_string(i + 1)).c_str()));
    }
    gp_Trsf away;
    away.SetTranslation(gp_Vec(100, 0, 0));
    const TDF_Label bolt = tool->AddShape(BRepPrimAPI_MakeBox(5, 5, 30).Shape().Moved(TopLoc_Location(away)), false);
    TDataStd_Name::Set(bolt, "Bolt");
    STEPCAFControl_Writer writer;
    ASSERT_TRUE(writer.Transfer(document));
    ASSERT_EQ(writer.Write(step.toLocal8Bit().constData()), IFSelect_RetDone);
    XCAFApp_Application::GetApplication()->Close(document);
  }
  ASSERT_TRUE(m_project.importCad(step));
  const QString file = m_project.projectPath(m_project.cadItem("plates")->file);
  ASSERT_EQ(GeometryConverter::listStepBodies(file).bodies.size(), 4);
  QString message;
  bool done = false;
  QObject::connect(&m_workflow, &MeshWorkflow::cadBodiesEdited, [&](const QString &, const QString &text) { message = text; done = true; });

  m_workflow.removeCadBodies("plates", {3});
  ASSERT_TRUE(pumpUntil([&] { return done; }, 60000));
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_FALSE(message.isEmpty());
  GeometryConverter::StepBodies bodies = GeometryConverter::listStepBodies(file);
  ASSERT_EQ(bodies.bodies.size(), 3);

  done = false;
  m_workflow.combineCadBodies("plates", {0, 1, 2});
  ASSERT_TRUE(pumpUntil([&] { return done; }, 60000));
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  bodies = GeometryConverter::listStepBodies(file);
  ASSERT_EQ(bodies.bodies.size(), 1);
  EXPECT_NEAR(bodies.bodies.first().volume, 3 * 40e-3 * 40e-3 * 10e-3, 1e-9);
  EXPECT_EQ(fluidx::Model::load(file.toStdString()).bodies().size(), 1u);

  // Each undone in turn brings the file back as it was
  ASSERT_TRUE(m_history.undo(false));
  EXPECT_EQ(GeometryConverter::listStepBodies(file).bodies.size(), 3);
  ASSERT_TRUE(m_history.undo(false));
  EXPECT_EQ(GeometryConverter::listStepBodies(file).bodies.size(), 4);
}

// A part from SolidWorks, which models y up: turned on import so its y is z here, as an
// operation of its own that Undo takes back, the import staying
TEST_F(FluidDomainProjectTest, AStepFromAYUpProgramIsTurnedOnImportAndTheTurnIsUndone) {
  const QString step = m_dir.filePath("bracket.step");
  {
    Handle(TDocStd_Document) document;
    XCAFApp_Application::GetApplication()->NewDocument("MDTV-XCAF", document);
    XCAFDoc_DocumentTool::SetLengthUnit(document, 1.0, UnitsMethods_LengthUnit_Millimeter);
    Handle(XCAFDoc_ShapeTool) tool = XCAFDoc_DocumentTool::ShapeTool(document->Main());
    // 100 mm along x, 20 mm tall along y, 50 mm deep along z
    const TDF_Label body = tool->AddShape(BRepPrimAPI_MakeBox(100, 20, 50).Shape(), false);
    TDataStd_Name::Set(body, "Bracket");
    STEPCAFControl_Writer writer;
    ASSERT_TRUE(writer.Transfer(document));
    ASSERT_EQ(writer.Write(step.toLocal8Bit().constData()), IFSelect_RetDone);
    XCAFApp_Application::GetApplication()->Close(document);
  }
  {
    QFile file(step);
    ASSERT_TRUE(file.open(QIODevice::ReadOnly));
    QByteArray text = file.readAll();
    file.close();
    const qsizetype end = text.indexOf("ENDSEC;");
    text = text.left(end).replace("Open CASCADE", "SolidWorks") + text.mid(end);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(text);
  }
  QString message;
  bool turned = false;
  QObject::connect(&m_workflow, &MeshWorkflow::cadTurned, [&](const QString &, const QString &text) { message = text; turned = true; });
  ASSERT_TRUE(m_project.importCad(step));
  EXPECT_EQ(m_project.cadItem("bracket")->madeIn, QStringLiteral("SolidWorks"));
  ASSERT_TRUE(pumpUntil([&] { return turned; }, 60000));
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  EXPECT_TRUE(message.contains("SolidWorks")) << message.toStdString();
  EXPECT_EQ(CadOrientation::upBefore(m_project.cadItem("bracket")->turn), QStringLiteral("+y"));

  const QString file = m_project.projectPath(m_project.cadItem("bracket")->file);
  const auto extent = [&](const QString &stepFile) {
    QTemporaryDir out;
    const QString stl = out.filePath("b.stl");
    EXPECT_TRUE(GeometryConverter::toStl(stepFile, stl).error.isEmpty());
    std::array<double, 3> low{1e30, 1e30, 1e30}, high{-1e30, -1e30, -1e30};
    QFile in(stl);
    EXPECT_TRUE(in.open(QIODevice::ReadOnly | QIODevice::Text));
    while (!in.atEnd()) {
      const QList<QByteArray> words = in.readLine().simplified().split(' ');
      if (words.size() == 4 && words[0] == "vertex")
        for (int k = 0; k < 3; ++k) {
          low[k] = std::min(low[k], words[k + 1].toDouble());
          high[k] = std::max(high[k], words[k + 1].toDouble());
        }
    }
    return std::array<double, 3>{high[0] - low[0], high[1] - low[1], high[2] - low[2]};
  };
  auto size = extent(file);
  EXPECT_NEAR(size[0], 0.1, 1e-6);
  EXPECT_NEAR(size[1], 0.05, 1e-6);
  EXPECT_NEAR(size[2], 0.02, 1e-6);
  // Saved: reopened, it is not turned again
  QFile project(m_project.filePath());
  ASSERT_TRUE(project.open(QIODevice::ReadOnly));
  const QJsonObject saved = QJsonDocument::fromJson(project.readAll()).object();
  const QJsonObject savedItem = saved.value("cad").toArray().first().toObject();
  EXPECT_EQ(savedItem.value("madeIn").toString(), QStringLiteral("SolidWorks"));
  EXPECT_EQ(savedItem.value("turn").toArray().size(), 9);

  // By hand: its x (as it is now) up
  turned = false;
  m_workflow.turnCadUp("bracket", "+x");
  ASSERT_TRUE(pumpUntil([&] { return turned; }, 60000));
  size = extent(file);
  EXPECT_NEAR(size[2], 0.1, 1e-6);
  // The imported file's x is up now
  EXPECT_EQ(CadOrientation::upBefore(m_project.cadItem("bracket")->turn), QStringLiteral("+x"));

  // A quarter turn about z from the ⋮ menu: x and y swap
  turned = false;
  m_workflow.rotateCad("bracket", "z", 90);
  ASSERT_TRUE(pumpUntil([&] { return turned; }, 60000));
  size = extent(file);
  EXPECT_NEAR(size[0], 0.05, 1e-6);
  EXPECT_NEAR(size[1], 0.02, 1e-6);
  EXPECT_NEAR(size[2], 0.1, 1e-6);
  ASSERT_TRUE(m_history.undo(false));
  EXPECT_NEAR(extent(file)[0], 0.02, 1e-6);

  // Each undone in turn; the import stays
  ASSERT_TRUE(m_history.undo(false));
  EXPECT_NEAR(extent(file)[2], 0.02, 1e-6);
  ASSERT_TRUE(m_history.undo(false));
  ASSERT_NE(m_project.cadItem("bracket"), nullptr);
  EXPECT_TRUE(CadOrientation::isIdentity(m_project.cadItem("bracket")->turn));
  size = extent(file);
  EXPECT_NEAR(size[1], 0.02, 1e-6);
  EXPECT_NEAR(size[2], 0.05, 1e-6);
}

namespace {

// chtMultiRegionSimpleFoam set up as hx_case is, and run 20 iterations: what a user does in
// the Physics, Boundary Conditions, Numerics, and Run tabs
void setUpAndRunShellAndTube(ProjectManager &project, MeshWorkflow &workflow, PhysicsSetup &physics, SimulationRunner &simulation,
                             FoamJobRunner &runner, QStringList &errors) {
  const auto idle = [&](int ms) { return pumpUntil([&] { return !workflow.isBusy() && !runner.isRunning() && !simulation.isRunning(); }, ms); };
  // ── Physics: chtMultiRegionSimpleFoam, as hx_case is set up ──
  ASSERT_TRUE(physics.setSolver("chtMultiRegionSimpleFoam"));
  physics.syncRegions(workflow.meshRegionPatches(), workflow.patchTypes());
  ASSERT_EQ(physics.regions().size(), 3);
  CaseSetup setup = project.caseModel().setup;
  setup.materials.append({"HotWater", "thermoFluid", QJsonObject{{"molWeight", 18.015}, {"Cp", 4190}, {"mu", 4.04e-4}, {"Pr", 2.55}, {"Hf", 0}, {"rho0", 977.8}}});
  setup.materials.append({"ColdWater", "thermoFluid", QJsonObject{{"molWeight", 18.015}, {"Cp", 4178}, {"mu", 7.97e-4}, {"Pr", 5.42}, {"Hf", 0}, {"rho0", 995.7}}});
  setup.materials.append({"Stainless316", "solid", QJsonObject{{"rho", 8000}, {"Cp", 500}, {"kappa", 16.3}}});
  project.setSetup(setup);
  for (const auto &[region, material, temperature] : {std::tuple{"TubeFluid", "HotWater", 353.15}, std::tuple{"ShellFluid", "ColdWater", 293.15},
                                                      std::tuple{"Bundle", "Stainless316", 323.15}}) {
    physics.setValue(QStringLiteral("regions/%1/material").arg(region), material);
    physics.setValue(QStringLiteral("regions/%1/initialFields/T").arg(region), temperature);
    // hx_case's limited non-orthogonal correction in every region (Numerics): plain corrected
    // overshoots on the snapped mesh's skewed cells, and the bundle's T ran away (424 K by
    // iteration 13, below 0 K by 14)
    physics.setValue(QStringLiteral("regions/%1/numerics/fvSchemes/laplacianSchemes/default").arg(region), "Gauss linear limited corrected 0.33");
    physics.setValue(QStringLiteral("regions/%1/numerics/fvSchemes/snGradSchemes/default").arg(region), "limited corrected 0.33");
    if (QLatin1String(region) != QLatin1String("Bundle")) {
      physics.setValue(ScopePath::moduleOption(region, "compressibleFlow", "equationOfState"), "rhoConst");
      physics.setValue(QStringLiteral("regions/%1/initialFields/p").arg(region), 100000);
      // hx_case's SIMPLE: a momentum predictor and its relaxation
      physics.setValue(QStringLiteral("regions/%1/numerics/fvSolution/SIMPLE/momentumPredictor").arg(region), "yes");
      physics.setValue(QStringLiteral("regions/%1/numerics/fvSolution/relaxationFactors/fields/p_rgh").arg(region), 0.3);
      physics.setValue(QStringLiteral("regions/%1/numerics/fvSolution/relaxationFactors/equations/U").arg(region), 0.7);
      physics.setValue(QStringLiteral("regions/%1/numerics/fvSolution/relaxationFactors/equations/h").arg(region), 0.9);
    }
  }
  // Inlets by flow rate and temperature, outlets at 1 bar: ports by where their plugs were
  // (0 tube in, 1 tube out, 2 shell top: out, 3 shell bottom: in, 4 and 5 the bolt hole: walls)
  const auto patchOf = [&](const QString &region, const QString &port) {
    for (const QVariant &patch : physics.regionView(region).value("patches").toList()) {
      const QString name = patch.toMap()["name"].toString();
      if (name == port || name.endsWith("_" + port))
        return name;
    }
    return QString();
  };
  const auto inlet = [&](const QString &region, const QString &port, double litresPerMinute, double temperature) {
    const QString patch = patchOf(region, port);
    ASSERT_FALSE(patch.isEmpty()) << port.toStdString();
    const QString path = ScopePath::patch(region, patch);
    ASSERT_TRUE(physics.applyPreset(path, "velocityInlet", {{"mode", "flowRate"}, {"amount", litresPerMinute / 60000}}));
    physics.setValue(path + "/T/type", "fixedValue");
    physics.setValue(path + "/T/value", temperature);
  };
  const auto outlet = [&](const QString &region, const QString &port) {
    const QString patch = patchOf(region, port);
    ASSERT_FALSE(patch.isEmpty()) << port.toStdString();
    ASSERT_TRUE(physics.applyPreset(ScopePath::patch(region, patch), "pressureOutlet", {{"pressure", 100000}}));
  };
  inlet("TubeFluid", "port_0", 93.4, 353.15);
  outlet("TubeFluid", "port_1");
  inlet("ShellFluid", "port_3", 60, 293.15);
  outlet("ShellFluid", "port_2");
  for (const char *bolt : {"port_4", "port_5"}) {
    const QString patch = patchOf("ShellFluid", bolt);
    if (!patch.isEmpty())
      physics.setValue(ScopePath::patch("ShellFluid", patch) + "/role", "wall");
  }
  physics.setValue("case/time/endTime", 20);
  physics.setValue("case/time/writeInterval", 20);
  QStringList setupErrors;
  for (const QVariant &issue : physics.issues()) {
    if (issue.toMap()["severity"] == "error")
      setupErrors << issue.toMap()["message"].toString();
  }
  ASSERT_TRUE(setupErrors.isEmpty()) << setupErrors.join('\n').toStdString();

  // ── Run: 20 iterations on 16 processes ──
  // Meshing's files the case replaces (its decomposeParDict) are confirmed, as the
  // overwrite dialog does
  QStringList confirmed;
  QObject::connect(&simulation, &SimulationRunner::overwriteConfirmationRequired,
                   [&](const QString &file, const QString &) { confirmed << file; });
  // Written as Write Case Only with its dialog confirmed: a case written before (its
  // system/<region>/ dictionaries, then edited) would be asked about first
  ASSERT_TRUE(simulation.writeCase(true));
  simulation.run();
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  ASSERT_TRUE(idle(3600000));
  qInfo().noquote() << "Confirmed:" << confirmed.join(", ") << "| state" << simulation.state() << simulation.message();
  EXPECT_TRUE(simulation.state() == "completed" || simulation.state() == "converged") << simulation.message().toStdString();
  for (const char *field : {"TubeFluid/h", "ShellFluid/h", "Bundle/h", "TubeFluid/p_rgh"})
    EXPECT_FALSE(simulation.residualSeries(field).isEmpty()) << field;
  const QString caseDirectory = project.caseDirectory();
  for (const char *file : {"20/TubeFluid/T", "20/ShellFluid/U", "20/Bundle/T"})
    EXPECT_TRUE(QFile::exists(QDir(caseDirectory).filePath(file))) << file;
}

} // namespace

// ── The shell and tube heat exchanger, from its STEP file to a conjugate heat transfer run ──
// What a user does in STORM, by the functions its panels call: the STEP imported; the tube
// side and the shell side extracted from it as two fluids (Fluid Domain: plugs on the four
// nozzles, and two over a bolt hole the CAD cut through the bottom shell nozzle); the tube
// bundle (tubes, tubesheets, baffles, and the four rods filling tubes) added as one solid
// (Bodies as a Part, merged); each a region; converted to STL; meshed by snappyHexMesh in
// three regions as /home/amin/Downloads/cpu/hx_case is (a 5 × 1.5 × 1.5 mm block, level 1 on
// the bundle) and split; and chtMultiRegionSimpleFoam set up as that case is and run a few
// iterations. Long (minutes, 4 million cells on 16 processes): set STORM_TEST_BASHRC and
// STORM_TEST_HX=1 (STORM_TEST_HX_DIR keeps the project there).
TEST(ShellAndTubeTest, FromTheStepFileToAConjugateHeatTransferRun) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty() || qEnvironmentVariable("STORM_TEST_HX") != QLatin1String("1"))
    GTEST_SKIP() << "STORM_TEST_BASHRC and STORM_TEST_HX=1 are not set";
  QTemporaryDir temporary;
  const QString parent = qEnvironmentVariableIsSet("STORM_TEST_HX_DIR") ? qEnvironmentVariable("STORM_TEST_HX_DIR") : temporary.path();
  QDir().mkpath(parent);
  const int processors = 16;
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  History history(&project, &runner);
  MeshWorkflow workflow(&project, &runner);
  workflow.setHistory(&history);
  project.setHistory(&history);
  PhysicsSetup physics(&project);
  SimulationRunner simulation(&project, &runner, &history);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });
  QObject::connect(&simulation, &SimulationRunner::errorOccurred, [&](const QString &message) { errors << message; });
  const auto idle = [&](int ms) { return pumpUntil([&] { return !workflow.isBusy() && !runner.isRunning() && !simulation.isRunning(); }, ms); };

  ASSERT_TRUE(project.newProject(parent, "shellAndTube", "", processors, processors)) ;
  ASSERT_TRUE(project.importCad(QStringLiteral(STORM_TEST_CAD_DIR "/Shell and Tube Heat exchanger.step")));
  const QString source = QStringLiteral("Shell and Tube Heat exchanger");
  const CadItem *assembly = project.cadItem(source);
  ASSERT_NE(assembly, nullptr);

  // ── Fluid Domain: one extraction, both sides kept as a fluid each ──
  const fluidx::Model model = fluidx::Model::load(project.projectPath(assembly->file).toStdString());
  fluidx::Job job;
  job.auto_openings = false; // fluidx finds no bore here: the nozzles are plugged by hand
  const std::vector<int> bodies = fluidx::selectBodies(model, job);
  // On each nozzle's end face: tube in and out on the axis, the shell's top (x 190) and bottom (x 572)
  for (const fluidx::Vec3 &at : {fluidx::Vec3{-194, 0, 30}, fluidx::Vec3{956, 0, 30}, fluidx::Vec3{220, 0, 100.2}, fluidx::Vec3{602, 0, -100.2}})
    job.extra_plugs.push_back(fluidx::plugAtPoint(model, bodies, at, job.settings));
  // The bolt hole the CAD cut through the bottom shell nozzle, on either side of its bore
  job.extra_plugs.push_back(fluidx::Plug{{545.7, 0, -92.2}, {-1, 0, 0}, 6.2, 40});
  job.extra_plugs.push_back(fluidx::Plug{{598.3, 0, -92.2}, {1, 0, 0}, 6.2, 40});
  const auto openings = fluidx::jobOpenings(model, job);
  fluidx::Result result = fluidx::extract(model, job, openings);
  EXPECT_TRUE(result.leaking_openings.empty());
  // The two largest regions: the tube side, then the shell side
  std::vector<fluidx::Region> regions = result.regions;
  std::sort(regions.begin(), regions.end(), [](const auto &a, const auto &b) { return a.volume > b.volume; });
  ASSERT_GE(regions.size(), 2u);
  EXPECT_NEAR(regions[0].volume, 6.90e6, 0.01e6); // hx_case's TubeFluid, 6.90 L
  EXPECT_NEAR(regions[1].volume, 6.69e6, 0.01e6); // and ShellFluid, 6.69 L
  const auto addFluid = [&](const fluidx::Region &region, const QString &name) {
    fluidx::keepRegions(result, fluidx::KeepMode::Ids, {region.id});
    QTemporaryDir staging;
    SavedFluidDomain saved;
    QString error;
    ASSERT_TRUE(saveFluidDomain(result, staging.path(), name, &saved, &error)) << error.toStdString();
    CadItem fluid;
    fluid.id = name;
    fluid.kind = "fluid";
    fluid.source = source;
    fluid.ports = saved.ports;
    fluid.hasLocation = saved.hasLocation;
    fluid.location = saved.location;
    ASSERT_TRUE(project.addFluidDomain(fluid, staging.path(), &error)) << error.toStdString();
  };
  addFluid(regions[0], "TubeFluid");
  addFluid(regions[1], "ShellFluid");

  // ── Bodies as a Part: the bundle, merged into one solid ──
  QVariantList listed;
  QObject::connect(&workflow, &MeshWorkflow::cadBodiesListed, [&](const QString &, const QVariantList &bodiesListed) { listed = bodiesListed; });
  workflow.listCadBodies(source);
  ASSERT_TRUE(pumpUntil([&] { return !listed.isEmpty(); }, 120000));
  QVariantList bundle;
  for (const QVariant &body : listed) {
    if (body.toMap()["name"].toString().startsWith("Baffle and Tube"))
      bundle << body.toMap()["index"];
  }
  QStringList listedNames;
  for (const QVariant &body : listed)
    listedNames << body.toMap()["name"].toString();
  // One part of five solids, the tubes (with tubesheets and baffles) and the four rods: five
  // bodies, as fluidx and CAD programs list them
  ASSERT_EQ(bundle.size(), 5) << listedNames.mid(0, 12).join(" | ").toStdString();
  QString added;
  QObject::connect(&workflow, &MeshWorkflow::cadBodiesAdded, [&](const QString &name) { added = name; });
  workflow.addCadBodies(source, bundle, "Bundle", "solid", true);
  // Merged: one solid without the faces between the tubes and the rods in them
  ASSERT_TRUE(pumpUntil([&] { return !added.isEmpty() || !errors.isEmpty(); }, 300000));
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  EXPECT_EQ(added, "Bundle");
  workflow.setGeometryRegion("TubeFluid", "fluid");
  workflow.setGeometryRegion("ShellFluid", "fluid");
  EXPECT_EQ(workflow.geometryRegion("Bundle"), "solid");

  // ── To STL, then a mesh of three regions ──
  // 0.1 mm and 10°: the tubes are 16.9 mm across, their walls 1 mm thick
  workflow.convertCad({"TubeFluid", "ShellFluid", "Bundle"}, {{"deviation", 0.1}, {"deviationUnit", "mm"}, {"angle", 10}});
  ASSERT_TRUE(idle(600000));
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  QVariantList meshRegions = workflow.meshRegions();
  // Each from its geometry, the default left out (its point was in a fluid), all with points
  ASSERT_EQ(meshRegions.size(), 4);
  EXPECT_FALSE(meshRegions[0].toMap()["kept"].toBool());
  for (int i = 1; i < 4; ++i)
    EXPECT_TRUE(meshRegions[i].toMap()["hasLocation"].toBool()) << meshRegions[i].toMap()["name"].toString().toStdString();
  // The second fluid's patches have its name
  QStringList shellPatches;
  for (const StlPatch &patch : project.caseModel().stlPatches.value("ShellFluid"))
    shellPatches << patch.name;
  EXPECT_TRUE(shellPatches.contains("ShellFluid_walls")) << shellPatches.join(' ').toStdString();

  // The view reports each STL's bounds as it reads it; here they come from the files
  QVariantMap bounds;
  for (const QString &file : project.geometryFiles()) {
    std::array<double, 3> low{}, high{};
    if (stlBounds(file, low, high))
      bounds.insert(QFileInfo(file).completeBaseName(), QVariantList{low[0], high[0], low[1], high[1], low[2], high[2]});
  }
  workflow.setStlBounds(bounds);
  errors.clear();
  const double min[3] = {-0.195, -0.0675, -0.10125}, max[3] = {0.960, 0.0675, 0.10125};
  const int cells[3] = {231, 90, 135};
  for (int axis = 0; axis < 3; ++axis) {
    workflow.setDomainValue("min", axis, min[axis]);
    workflow.setDomainValue("max", axis, max[axis]);
    workflow.setDomainValue("cells", axis, cells[axis]);
  }
  // Level 0 on the fluids' outer walls, 1 on the bundle, which is every interface
  workflow.setSnappyValue("surfaceLevelMin", 0);
  workflow.setSnappyValue("surfaceLevelMax", 0);
  workflow.setSnappyValue("featureLevel", 1);
  workflow.setSnappyValue("cellsBetweenLevels", 2);
  workflow.setPatchLevel("Bundle", "min", 1);
  workflow.setPatchLevel("Bundle", "max", 1);
  workflow.generateSnappyMesh(true);
  ASSERT_TRUE(idle(3600000));
  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  const QVariantMap report = workflow.regionReport();
  ASSERT_TRUE(report["complete"].toBool());
  qInfo().noquote() << "Regions:" << QJsonDocument::fromVariant(report).toJson();
  QStringList names;
  for (const QVariant &region : report["regions"].toList())
    names << region.toMap()["name"].toString();
  names.sort();
  EXPECT_EQ(names, (QStringList{"Bundle", "ShellFluid", "TubeFluid"}));
  EXPECT_EQ(report["unassignedCells"].toInt(), 0);
  EXPECT_EQ(report["interfaces"].toList().size(), 2); // each fluid with the bundle; the fluids do not touch

  setUpAndRunShellAndTube(project, workflow, physics, simulation, runner, errors);
}

// The same project, meshed by the test above and kept in STORM_TEST_HX_DIR, set up and run again
TEST(ShellAndTubeTest, TheMeshedProjectRuns) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  const QString file = qEnvironmentVariable("STORM_TEST_HX_DIR") + "/shellAndTube/shellAndTube.storm";
  if (bashrc.isEmpty() || qEnvironmentVariable("STORM_TEST_HX") != QLatin1String("run") || !QFile::exists(file))
    GTEST_SKIP() << "STORM_TEST_BASHRC, STORM_TEST_HX=run, and a meshed project in STORM_TEST_HX_DIR are needed";
  ProjectManager project;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  History history(&project, &runner);
  MeshWorkflow workflow(&project, &runner);
  workflow.setHistory(&history);
  project.setHistory(&history);
  PhysicsSetup physics(&project);
  SimulationRunner simulation(&project, &runner, &history);
  QStringList errors;
  QObject::connect(&simulation, &SimulationRunner::errorOccurred, [&](const QString &message) { errors << message; });
  ASSERT_TRUE(project.openProject(file));
  setUpAndRunShellAndTube(project, workflow, physics, simulation, runner, errors);
}

#endif // STORM_HAS_FLUIDX

