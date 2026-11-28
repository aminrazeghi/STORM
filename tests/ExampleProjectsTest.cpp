#include "ExampleProjects.h"
#include "ProjectManager.h"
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
  EXPECT_TRUE(QFileInfo::exists(dir.path() + "/vortexShed/vortexShed.foam"));

  EXPECT_FALSE(project.newProjectFromExample(dir.path(), "noSuchExample"));
}
