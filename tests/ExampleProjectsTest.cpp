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
  EXPECT_EQ(vortex.value("mesh").toString(), "blockMesh");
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
  EXPECT_EQ(created, QStringList{"blockMesh"});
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
  EXPECT_EQ(setup.values.value("regions/solid/patches/patch4/T/value").toDouble(), 573);

  // Another example's mesh is not imported
  ASSERT_TRUE(project.newProjectFromExample(dir.path(), "vortexShed"));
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
