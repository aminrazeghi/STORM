#include "ExampleProjects.h"
#include "ProjectManager.h"
#include "cfdengine/StlFile.h"
#include "cfdengine/solvers/scope/CaseSetup.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <gtest/gtest.h>

namespace {

const QString kExamples = QStringLiteral(STORM_EXAMPLES_DIR);

QByteArray contents(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

TEST(ExampleProjectsTest, TheVortexSheddingExampleIsListedWithItsPicture) {
  const QVariantList examples = ExampleProjects::list(kExamples);
  ASSERT_FALSE(examples.isEmpty());
  QVariantMap vortex;
  for (const QVariant &example : examples)
    if (example.toMap().value("id") == "vortexShed")
      vortex = example.toMap();
  ASSERT_FALSE(vortex.isEmpty());
  EXPECT_EQ(vortex.value("title").toString(), "Vortex Shedding");
  // Its blockMeshDict, imported as Import Mesh brings one in
  EXPECT_EQ(vortex.value("mesh").toString(), "import");
  EXPECT_TRUE(vortex.value("preview").toString().endsWith("/vortexShed/preview.png"));
  // Only the setup: no mesh or results to copy
  EXPECT_FALSE(QFileInfo::exists(kExamples + "/vortexShed/case/constant/polyMesh"));
  EXPECT_TRUE(QFileInfo::exists(kExamples + "/vortexShed/case/system/blockMeshDict"));
  EXPECT_EQ(QFileInfo(kExamples + "/vortexShed/case/case.foam").size(), 0);
}

TEST(ExampleProjectsTest, AnExampleIsNamedAfterItselfUnlessTheNameIsTaken) {
  QTemporaryDir dir;
  EXPECT_EQ(ExampleProjects::freeName(dir.path(), "vortexShed"), "vortexShed");
  QDir(dir.path()).mkdir("vortexShed");
  QDir(dir.path()).mkdir("vortexShed_2");
  EXPECT_EQ(ExampleProjects::freeName(dir.path(), "vortexShed"), "vortexShed_3");
  EXPECT_TRUE(ExampleProjects::folder("../vortexShed", kExamples).isEmpty());
  EXPECT_TRUE(ExampleProjects::folder("noSuchExample", kExamples).isEmpty());
}

TEST(ExampleProjectsTest, OpeningAnExampleMakesAProjectOfACopy) {
  QTemporaryDir dir;
  ProjectManager project;
  project.setExamplesRoot(kExamples);
  QStringList created;
  int opened = 0;
  QObject::connect(&project, &ProjectManager::exampleCreated, [&](const QString &mesh) { created << mesh; });
  QObject::connect(&project, &ProjectManager::projectOpened, [&] { ++opened; });

  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "vortexShed"));
  ASSERT_EQ(opened, 1);
  EXPECT_EQ(created, QStringList{"import"});
  const QVariantMap dict = project.exampleMeshImport();
  EXPECT_EQ(dict.value("format").toString(), "blockMesh");
  EXPECT_EQ(dict.value("file").toString(), project.caseDirectory() + "/system/blockMeshDict");
  EXPECT_EQ(project.projectName(), "vortexShed");
  const QString caseDir = project.caseDirectory();
  EXPECT_EQ(caseDir, dir.path() + "/vortexShed/case");
  // Set up to run: the solver, its physics and conditions, from project.json
  EXPECT_EQ(project.solver(), "pimpleFoam");
  const CaseSetup &setup = project.caseModel().setup;
  EXPECT_EQ(setup.values.value("regions/fluid/modules/turbulence/model").toString(), "SpalartAllmarasDDES");
  EXPECT_EQ(setup.values.value("regions/fluid/patches/cylinder/role").toString(), "wall");
  EXPECT_EQ(setup.values.value("case/run/processors").toInt(), 4);
  EXPECT_EQ(setup.materials.size(), 1);
  // The case holds what STORM does not write: the mesh's dictionary
  for (const char *file : {"system/blockMeshDict", "case.foam"})
    EXPECT_EQ(contents(caseDir + "/" + file), contents(kExamples + "/vortexShed/case/" + file)) << file;
  EXPECT_TRUE(QFileInfo(caseDir + "/system/blockMeshDict").isWritable());
  EXPECT_EQ(contents(dir.path() + "/vortexShed/preview.png"), contents(kExamples + "/vortexShed/preview.png"));

  // Again: another copy, the first left as it is
  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "vortexShed"));
  EXPECT_EQ(project.projectName(), "vortexShed_2");
  EXPECT_TRUE(QFileInfo::exists(dir.path() + "/vortexShed/vortexShed.storm"));

  EXPECT_FALSE(project.newProjectFromExample(dir.path(), "noSuchExample"));
}

// The process counts chosen as it opens replace the example's own; the list says them
TEST(ExampleProjectsTest, AnExampleOpensOnTheProcessesChosen) {
  QVariantMap valve;
  for (const QVariant &example : ExampleProjects::list(kExamples))
    if (example.toMap().value("id") == "valve")
      valve = example.toMap();
  EXPECT_EQ(valve.value("meshProcessors").toInt(), 4);
  EXPECT_EQ(valve.value("solverProcessors").toInt(), 4);

  QTemporaryDir dir;
  ProjectManager project;
  project.setExamplesRoot(kExamples);
  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "valve", 2, 6));
  EXPECT_EQ(project.caseModel().snappy.processors, 2);
  EXPECT_EQ(project.caseModel().setup.values.value("case/run/processors").toInt(), 6);
  // Serial: no count at all, as a new project's
  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "valve", 1, 1));
  EXPECT_EQ(project.caseModel().snappy.processors, 1);
  EXPECT_FALSE(project.caseModel().setup.values.contains("case/run/processors"));
  // And saved so: the project read back has them
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(project.filePath()));
  EXPECT_EQ(reopened.caseModel().snappy.processors, 1);
}

TEST(ExampleProjectsTest, TheValveExampleBringsItsStlWithItsPatches) {
  QTemporaryDir dir;
  ProjectManager project;
  project.setExamplesRoot(kExamples);
  QStringList created;
  QObject::connect(&project, &ProjectManager::exampleCreated, [&](const QString &mesh) { created << mesh; });
  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "valve"));
  EXPECT_EQ(created, QStringList{"snappyHexMesh"});
  EXPECT_EQ(project.solver(), "simpleFoam");
  // The STL, listed and writable, with its four solids as the patches
  const QString stl = dir.path() + "/valve/geometry/valve.stl";
  EXPECT_EQ(project.geometryFiles(), QStringList{stl});
  EXPECT_EQ(contents(stl), contents(kExamples + "/valve/geometry/valve.stl"));
  EXPECT_TRUE(QFileInfo(stl).isWritable());
  const CaseModel &model = project.caseModel();
  ASSERT_EQ(model.stlPatches.value("valve").size(), 4);
  EXPECT_EQ(model.stlPatches.value("valve")[3].name, "walls");
  EXPECT_EQ(model.stlPatches.value("valve")[3].type, "wall");
  EXPECT_EQ(model.stlPatches.value("valve")[2].foamType(), "symmetry");
  // Meshed with snappyHexMesh on 4 processes, its point in the fluid set
  EXPECT_EQ(model.meshingMethod, MeshingMethod::SnappyHexMesh);
  EXPECT_EQ(model.snappy.processors, 4);
  EXPECT_TRUE(model.snappy.hasLocation);
  EXPECT_TRUE(model.snappy.addLayers);
  EXPECT_EQ(model.blockMesh.cells, (std::array<int, 3>{177, 24, 53}));
  EXPECT_EQ(model.setup.values.value("regions/fluid/patches/inlet/U/type").toString(), "flowRateInletVelocity");
}

// The flange: laplacianFoam in a solid, its mesh the tutorial's ANSYS file in the case,
// which Import Mesh converts from millimetres
TEST(ExampleProjectsTest, TheFlangeExampleImportsItsMeshFile) {
  QTemporaryDir dir;
  ProjectManager project;
  project.setExamplesRoot(kExamples);
  QStringList created;
  QObject::connect(&project, &ProjectManager::exampleCreated, [&](const QString &mesh) { created << mesh; });
  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "flange"));
  EXPECT_EQ(created, QStringList{"import"});
  EXPECT_EQ(project.solver(), "laplacianFoam");
  const QVariantMap mesh = project.exampleMeshImport();
  EXPECT_EQ(mesh.value("format").toString(), "ansys");
  EXPECT_DOUBLE_EQ(mesh.value("scale").toDouble(), 0.001);
  EXPECT_EQ(mesh.value("file").toString(), project.caseDirectory() + "/flange.ans");
  EXPECT_EQ(contents(mesh.value("file").toString()), contents(kExamples + "/flange/case/flange.ans"));
  EXPECT_TRUE(project.geometryFiles().isEmpty());
  const CaseSetup &setup = project.caseModel().setup;
  EXPECT_EQ(setup.tree.regions.first().type, "solid");
  EXPECT_EQ(setup.values.value("regions/solid/patches/bore/T/value").toDouble(), 573);

  // Another example's mesh is not imported
  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "valve"));
  EXPECT_TRUE(project.exampleMeshImport().isEmpty());
}

// The gyroid lattice's decimated OBJ becomes its STL, a solid of each face group, each a patch
TEST(ExampleProjectsTest, TheGyroidLatticeExampleMakesItsStlFromTheObj) {
  QTemporaryDir dir;
  ProjectManager project;
  project.setExamplesRoot(kExamples);
  QStringList created;
  QObject::connect(&project, &ProjectManager::exampleCreated, [&](const QString &mesh) { created << mesh; });
  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "gyroidLattice"));
  EXPECT_EQ(created, QStringList{"snappyHexMesh"});
  EXPECT_EQ(project.solver(), "laplacianFoam");
  const QString stl = dir.path() + "/gyroidLattice/geometry/lattice.stl";
  EXPECT_EQ(project.geometryFiles(), QStringList{stl});
  EXPECT_EQ(stlPartNames(stl), (QStringList{"bottom", "top", "sides", "lattice_surface"}));
  const StlClosure closure = stlClosure(stl);
  EXPECT_TRUE(closure.closed());
  const CaseModel &model = project.caseModel();
  ASSERT_EQ(model.stlPatches.value("lattice").size(), 4);
  EXPECT_EQ(model.snappy.processors, 4);
  EXPECT_TRUE(model.snappy.hasLocation);
  EXPECT_EQ(model.blockMesh.cells, (std::array<int, 3>{62, 62, 70}));
}

// The heat sink comes as its STEP assembly and what STORM made of it: the fluid fluidx
// extracted and the heat sink's bodies, each converted already, so meshing starts at once
TEST(ExampleProjectsTest, TheSimpleHeatSinkExampleBringsItsCadConverted) {
  QTemporaryDir dir;
  ProjectManager project;
  project.setExamplesRoot(kExamples);
  QStringList created;
  QObject::connect(&project, &ProjectManager::exampleCreated, [&](const QString &mesh) { created << mesh; });
  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "simpleHeatSink"));
  EXPECT_EQ(created, QStringList{"snappyHexMesh"});
  EXPECT_EQ(project.solver(), "chtMultiRegionSimpleFoam");
  const QString geometry = dir.path() + "/simpleHeatSink/geometry/";
  EXPECT_EQ(project.geometryFiles(), (QStringList{geometry + "simpleHeatSink_fluid.stl", geometry + "simpleHeatSink_bodies.stl"}));
  EXPECT_EQ(stlPartNames(geometry + "simpleHeatSink_fluid.stl"), (QStringList{"walls", "port_0", "port_1"}));
  EXPECT_TRUE(stlClosure(geometry + "simpleHeatSink_fluid.stl").closed());
  EXPECT_TRUE(stlClosure(geometry + "simpleHeatSink_bodies.stl").closed());
  EXPECT_TRUE(QFile::exists(geometry + "simpleHeatSink_fluid_ports/port_0.step"));
  const CaseModel &model = project.caseModel();
  ASSERT_EQ(model.cad.size(), 3);
  // The part stands behind its fluid; the fluid and the bodies are up to date
  EXPECT_FALSE(model.cad[0].meshed);
  EXPECT_TRUE(project.cadPendingConversion().isEmpty());
  // The heat sink is a solid region beside the air
  ASSERT_EQ(model.snappy.regions.size(), 1);
  EXPECT_EQ(model.snappy.regions.first().type, QStringLiteral("solid"));
  EXPECT_EQ(model.snappy.processors, 4);
  EXPECT_EQ(model.setup.tree.regions.size(), 2);
  EXPECT_EQ(model.setup.values.value("regions/simpleHeatSink_bodies/material").toString(), QStringLiteral("Copper"));
  // Nothing of the machine it was made on
  QFile file(project.filePath());
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  EXPECT_FALSE(file.readAll().contains("/home/"));
}

// The shell and tube heat exchanger: its STEP, both fluids fluidx extracted and the bundle,
// converted already; their STLs bundled as OBJs for their size, with the patches renamed
TEST(ExampleProjectsTest, TheShellAndTubeExampleBringsBothFluidsAndTheBundle) {
  QTemporaryDir dir;
  ProjectManager project;
  project.setExamplesRoot(kExamples);
  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "shellAndTube"));
  EXPECT_EQ(project.solver(), "chtMultiRegionSimpleFoam");
  const QString geometry = dir.path() + "/shellAndTube/geometry/";
  EXPECT_EQ(project.geometryFiles(),
            (QStringList{geometry + "TubeFluid.stl", geometry + "ShellFluid.stl", geometry + "Bundle.stl"}));
  for (const char *name : {"TubeFluid.stl", "ShellFluid.stl", "Bundle.stl"}) {
    EXPECT_TRUE(stlClosure(geometry + name).closed()) << name;
    EXPECT_FALSE(QFile::exists(geometry + QString(name).replace(".stl", ".obj"))) << name;
  }
  EXPECT_EQ(stlPartNames(geometry + "ShellFluid.stl"), (QStringList{"walls", "port_2", "port_3", "port_4", "port_5"}));
  const CaseModel &model = project.caseModel();
  EXPECT_EQ(model.cad.size(), 4);
  EXPECT_TRUE(project.cadPendingConversion().isEmpty());
  QStringList shell;
  for (const StlPatch &patch : model.stlPatches.value("ShellFluid"))
    shell << patch.name;
  EXPECT_EQ(shell, (QStringList{"shellWalls", "shellInlet", "shellOutlet"}));
  EXPECT_EQ(model.snappy.regions.size(), 3);
  EXPECT_EQ(model.setup.tree.regions.size(), 3);
  EXPECT_EQ(model.setup.values.value("regions/ShellFluid/patches/shellInlet/role").toString(), QStringLiteral("inlet"));
}

// The enclosure: its 42-part STEP, the air fluidx extracted (named air), the CPU and the
// heat sink solids, converted already
TEST(ExampleProjectsTest, TheHeatSinkEnclosureExampleBringsItsAirAndSolids) {
  QTemporaryDir dir;
  ProjectManager project;
  project.setExamplesRoot(kExamples);
  // The tree is told of its CAD, not only once it is opened again
  qsizetype told = 0;
  QObject::connect(&project, &ProjectManager::cadChanged, [&] { told = project.cadItems().size(); });
  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "heatSinkEnclosure"));
  EXPECT_EQ(told, 4);
  EXPECT_EQ(project.solver(), "chtMultiRegionSimpleFoam");
  const QString geometry = dir.path() + "/heatSinkEnclosure/geometry/";
  EXPECT_EQ(project.geometryFiles(), (QStringList{geometry + "air.stl", geometry + "CPU.stl", geometry + "HeatSink.stl"}));
  for (const char *name : {"air.stl", "CPU.stl", "HeatSink.stl"})
    EXPECT_TRUE(stlClosure(geometry + name).closed()) << name;
  const CaseModel &model = project.caseModel();
  EXPECT_EQ(model.cad.size(), 4);
  // The air's files were renamed, and its conversion's hash follows them
  EXPECT_TRUE(project.cadPendingConversion().isEmpty());
  ASSERT_EQ(model.stlPatches.value("air").size(), 3);
  EXPECT_EQ(model.stlPatches.value("air")[2].parts.size(), 9);
  EXPECT_EQ(model.snappy.regions.size(), 3);
  EXPECT_EQ(model.setup.values.value("regions/CPU/material").toString(), QStringLiteral("Silicon"));
  // 100 W released in the CPU's volume, and nothing into its face on the board
  EXPECT_EQ(model.setup.tree.regions.first().collections.value("addons.heatSource"), QStringList{"cpuPower"});
  EXPECT_EQ(model.setup.values.value("regions/CPU/addons.heatSource/cpuPower/Q").toDouble(), 100);
  EXPECT_FALSE(model.setup.values.contains("regions/CPU/patches/CPU/T/type"));
  QFile file(project.filePath());
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  EXPECT_FALSE(file.readAll().contains("/home/"));
}

// motorBike's OBJ, bundled for its size, becomes the project's STL: a solid of each of its
// 67 groups, all one patch, the wall the forces are measured on
TEST(ExampleProjectsTest, TheMotorbikeExampleMakesItsStlFromTheObj) {
  QTemporaryDir dir;
  ProjectManager project;
  project.setExamplesRoot(kExamples);
  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "motorBike"));
  const QString stl = dir.path() + "/motorBike/geometry/motorBike.stl";
  EXPECT_EQ(project.geometryFiles(), QStringList{stl});
  EXPECT_FALSE(QFile::exists(dir.path() + "/motorBike/geometry/motorBike.obj"));
  const QStringList parts = stlPartNames(stl);
  EXPECT_EQ(parts.size(), 67);
  const CaseModel &model = project.caseModel();
  ASSERT_EQ(model.stlPatches.value("motorBike").size(), 1);
  const StlPatch &patch = model.stlPatches.value("motorBike").first();
  EXPECT_EQ(patch.name, "motorBike");
  EXPECT_EQ(patch.type, "wall");
  // The patch has every part the converter wrote, so no rest is left
  QStringList listed = patch.parts;
  QStringList written = parts;
  listed.sort();
  written.sort();
  EXPECT_EQ(listed, written);
  EXPECT_TRUE(model.snappy.hasRegion);
  EXPECT_EQ(model.snappy.surfaceLevelMax, 6);
  EXPECT_TRUE(model.setup.values.value("case/run/initializeFlow").toBool());
}
