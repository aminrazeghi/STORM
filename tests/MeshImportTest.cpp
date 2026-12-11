#include "FakeFoamInstall.h"

#include "ProjectManager.h"
#include "cfdengine/FoamEnvironment.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/MeshImport.h"
#include "cfdengine/MeshWorkflow.h"
#include "cfdengine/PolyMeshFiles.h"
#include "cfdengine/solvers/ForkAdapter.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace {

const QString kMeshes = QStringLiteral(STORM_TEST_MESHES_DIR);

std::unique_ptr<IForkAdapter> esi() { return IForkAdapter::create(FoamEnvironment::Variant::Esi, QVersionNumber(2606)); }
std::unique_ptr<IForkAdapter> foundation() {
  return IForkAdapter::create(FoamEnvironment::Variant::Foundation, QVersionNumber(12));
}

const MeshImport::Format &format(const char *id) {
  const MeshImport::Format *found = MeshImport::format(QString::fromLatin1(id));
  EXPECT_NE(found, nullptr) << id;
  static const MeshImport::Format none;
  return found ? *found : none;
}

void writeFile(const QString &path, const QByteArray &contents = "x") {
  QDir().mkpath(QFileInfo(path).path());
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write(contents);
}

QByteArray readFile(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

TEST(MeshImportTest, EachForkNamesTheConvertersItHas) {
  // As found in applications/utilities/mesh/conversion of v2606 and 12
  const auto openCfd = esi();
  const auto theFoundation = foundation();
  for (const MeshImport::Format &entry : MeshImport::formats()) {
    EXPECT_TRUE(!openCfd->meshConverter(entry.id).isEmpty() || !theFoundation->meshConverter(entry.id).isEmpty())
        << entry.id.toStdString();
  }
  EXPECT_EQ(openCfd->meshConverter("gmsh"), QStringLiteral("gmshToFoam"));
  EXPECT_EQ(openCfd->meshConverter("adventure"), QStringLiteral("mshToFoam"));
  EXPECT_EQ(openCfd->meshConverter("ccm"), QStringLiteral("ccmToFoam"));
  EXPECT_EQ(theFoundation->meshConverter("ccm"), QStringLiteral("ccm26ToFoam"));
  for (const char *only : {"ensight", "fire"}) {
    EXPECT_FALSE(openCfd->meshConverter(only).isEmpty());
    EXPECT_TRUE(theFoundation->meshConverter(only).isEmpty());
    EXPECT_TRUE(theFoundation->missingConverterReason(only).contains("OpenCFD"));
  }
  for (const char *only : {"samm", "star3"}) {
    EXPECT_TRUE(openCfd->meshConverter(only).isEmpty());
    EXPECT_FALSE(theFoundation->meshConverter(only).isEmpty());
    EXPECT_TRUE(openCfd->missingConverterReason(only).contains("Foundation"));
  }
}

TEST(MeshImportTest, ArgumentsFollowEachConverter) {
  // A file, with -scale only where it is not the converter's own default
  EXPECT_EQ(MeshImport::arguments(format("fluent"), "esi", "/m/a.msh", 1, {}), QStringList({"/m/a.msh"}));
  EXPECT_EQ(MeshImport::arguments(format("fluent"), "esi", "a.msh", 0.001, {{"2D", 0.1}, {"writeZones", true}}),
            QStringList({"-2D", "0.10000000000000001", "-writeZones", "-scale", "0.001", "a.msh"}));
  // STAR-CD v4 takes millimetres unless told: 0.001 is its default, 1 must be said
  EXPECT_EQ(MeshImport::arguments(format("star4"), "esi", "/m/wing.vrt", 0.001, {}), QStringList({"/m/wing"}));
  EXPECT_EQ(MeshImport::arguments(format("star4"), "esi", "/m/wing.cel", 1, {{"solids", true}}),
            QStringList({"-solids", "-scale", "1", "/m/wing"}));
  EXPECT_EQ(MeshImport::arguments(format("star3"), "foundation", "/m/n.vrt.gz", 1, {}), QStringList({"/m/n"}));
  EXPECT_EQ(MeshImport::arguments(format("tetgen"), "esi", "box.face", 1, {}), QStringList({"box"}));
  // KIVA's file goes with -file; a choice at its default is not written
  EXPECT_EQ(MeshImport::arguments(format("kiva"), "esi", "/k/otape17", 1, {{"version", "kiva3v"}}),
            QStringList({"-file", "/k/otape17"}));
  EXPECT_EQ(MeshImport::arguments(format("kiva"), "esi", "/k/otape17", 1, {{"version", "kiva3"}}),
            QStringList({"-version", "kiva3", "-file", "/k/otape17"}));
  // PLOT3D's files are taken as without IBLANK values unless said
  EXPECT_EQ(MeshImport::arguments(format("plot3d"), "esi", "g.xyz", 1, {}), QStringList({"-noBlank", "g.xyz"}));
  EXPECT_EQ(MeshImport::arguments(format("plot3d"), "esi", "g.xyz", 1, {{"noBlank", false}, {"singleBlock", true}}),
            QStringList({"-singleBlock", "g.xyz"}));
  // No -scale where the converter has none
  EXPECT_EQ(MeshImport::arguments(format("gmsh"), "esi", "b.msh", 0.001, {}), QStringList({"b.msh"}));
  // The Foundation's ccm26ToFoam has neither -scale nor OpenCFD's options
  EXPECT_EQ(MeshImport::arguments(format("ccm"), "foundation", "c.ccm", 0.001, {{"solids", true}}), QStringList({"c.ccm"}));
  EXPECT_EQ(MeshImport::arguments(format("ccm"), "esi", "c.ccm", 0.001, {{"solids", true}}),
            QStringList({"-solids", "-scale", "0.001", "c.ccm"}));
}

TEST(MeshImportTest, AFileSetNeedsItsFilesBesideTheOneChosen) {
  QTemporaryDir dir;
  const MeshImport::Format &star = format("star4");
  writeFile(dir.filePath("wing.bnd"));
  writeFile(dir.filePath("wing.vrt"));
  EXPECT_TRUE(MeshImport::inputProblem(star, dir.filePath("wing.bnd")).contains("wing.cel"));
  // Gzipped, as OpenFOAM reads it
  writeFile(dir.filePath("wing.cel.gz"));
  EXPECT_TRUE(MeshImport::inputProblem(star, dir.filePath("wing.bnd")).isEmpty());
  EXPECT_EQ(MeshImport::inputFiles(star, dir.filePath("wing.bnd")),
            QStringList({dir.filePath("wing.bnd"), dir.filePath("wing.vrt"), dir.filePath("wing.cel.gz")}));
  EXPECT_FALSE(MeshImport::inputProblem(format("gmsh"), dir.filePath("missing.msh")).isEmpty());
}

TEST(MeshImportTest, AConverterTheInstallationLacksIsNotAvailable) {
  QTemporaryDir dir;
  writeFile(dir.filePath("etc/bashrc"), "export WM_PROJECT_VERSION=v2606\n");
  writeFile(dir.filePath("platforms/linux64GccDPInt32Opt/bin/gmshToFoam"));
  QFile(dir.filePath("platforms/linux64GccDPInt32Opt/bin/gmshToFoam")).setPermissions(QFile::ReadOwner | QFile::ExeOwner);
  EXPECT_TRUE(FoamEnvironment::hasProgram(dir.filePath("etc/bashrc"), "gmshToFoam"));
  EXPECT_TRUE(FoamEnvironment::hasProgram(dir.path(), "gmshToFoam"));
  EXPECT_FALSE(FoamEnvironment::hasProgram(dir.filePath("etc/bashrc"), "ccmToFoam"));

  const auto installed = [&](const QString &program) { return FoamEnvironment::hasProgram(dir.path(), program); };
  const QVariantMap gmsh = MeshImport::describe(format("gmsh"), *esi(), installed);
  EXPECT_TRUE(gmsh["available"].toBool());
  EXPECT_EQ(gmsh["program"].toString(), QStringLiteral("gmshToFoam"));
  const QVariantMap ccm = MeshImport::describe(format("ccm"), *esi(), installed);
  EXPECT_FALSE(ccm["available"].toBool());
  EXPECT_TRUE(ccm["reason"].toString().contains("libccmio"));
  const QVariantMap samm = MeshImport::describe(format("samm"), *esi(), installed);
  EXPECT_FALSE(samm["available"].toBool());
  EXPECT_TRUE(samm["program"].toString().isEmpty());
  // Not knowing the installation, each converter its fork has is offered
  EXPECT_TRUE(MeshImport::describe(format("ccm"), *esi(), {})["available"].toBool());
  // The Foundation's ccm26ToFoam takes no scale
  EXPECT_FALSE(MeshImport::describe(format("ccm"), *foundation(), {})["scales"].toBool());
}

TEST(MeshImportTest, TheWorkflowRefusesAConverterTheInstallationLacks) {
  QTemporaryDir dir;
  FakeFoamInstall install("12");
  FoamJobRunner runner;
  runner.setFoamBashrc(install.bashrc());
  ProjectManager project;
  MeshWorkflow workflow(&project, &runner);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });
  ASSERT_TRUE(project.newProject(dir.path(), "imported", "simpleFoam"));
  workflow.setInstallation(install.bashrc());

  // Neither the Foundation's EnSight converter nor this installation's Gmsh one exist
  const QVariantList formats = workflow.meshImportFormats();
  ASSERT_EQ(formats.size(), MeshImport::formats().size());
  for (const QVariant &entry : formats) {
    const QVariantMap map = entry.toMap();
    EXPECT_FALSE(map["available"].toBool()) << map["id"].toString().toStdString();
  }
  workflow.importMesh("ensight", kMeshes + "/box.msh", 1);
  workflow.importMesh("gmsh", kMeshes + "/box22.msh", 1);
  ASSERT_EQ(errors.size(), 2);
  EXPECT_TRUE(errors[0].contains("OpenCFD"));
  EXPECT_TRUE(errors[1].contains("gmshToFoam"));
  EXPECT_FALSE(workflow.isBusy());
  EXPECT_TRUE(workflow.importedMesh().isEmpty());
}

TEST(MeshImportTest, AFileSetFromAPathOpenFoamCannotReadIsCopiedWhole) {
  QTemporaryDir dir;
  FakeFoamInstall install;
  // Like star4ToFoam: reads <prefix>.vrt and .cel from the case's directory
  install.addProgram("star4ToFoam", R"(for last; do :; done
test -f system/controlDict || exit 3
echo "$@" > args
ls importing.* > copies
test -f "$last.vrt" && test -f "$last.cel" || exit 1
mkdir -p constant/polyMesh
echo 'note "nPoints:8  nCells:1  nFaces:6  nInternalFaces:0";' > constant/polyMesh/owner
touch constant/polyMesh/boundary
)");
  FoamJobRunner runner;
  runner.setFoamBashrc(install.bashrc());
  ProjectManager project;
  MeshWorkflow workflow(&project, &runner);
  QStringList errors;
  QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [&](const QString &message) { errors << message; });
  ASSERT_TRUE(project.newProject(dir.path(), "imported", "simpleFoam"));
  for (const char *name : {"wing.vrt", "wing.cel", "wing.bnd"})
    writeFile(dir.filePath(QStringLiteral("my meshes/") + name));

  workflow.importMesh("star4", dir.filePath("my meshes/wing.cel"), 1, R"({"solids": true})");
  ASSERT_TRUE(pumpUntil([&] { return !workflow.isBusy(); }));

  ASSERT_TRUE(errors.isEmpty()) << errors.join('\n').toStdString();
  const QString caseDirectory = project.caseDirectory();
  EXPECT_EQ(readFile(caseDirectory + "/args").trimmed(), QByteArray("-solids -scale 1 importing"));
  EXPECT_EQ(readFile(caseDirectory + "/copies"), QByteArray("importing.bnd\nimporting.cel\nimporting.vrt\n"));
  EXPECT_TRUE(QDir(caseDirectory).entryList({"importing*"}, QDir::Files).isEmpty());
  EXPECT_EQ(workflow.importedMesh()["format"].toString(), QStringLiteral("star4"));
  EXPECT_EQ(workflow.importedMesh()["formatLabel"].toString(), QStringLiteral("STAR-CD v4"));
  EXPECT_EQ(workflow.importedMesh()["file"].toString(), QStringLiteral("wing.cel"));

  // Kept with the project
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(project.filePath()));
  EXPECT_EQ(reopened.caseModel().importedMesh.format, QStringLiteral("star4"));
}

// ── With a real installation ──────────────────────────────────────────────────────

namespace {

// A file of the installation's tutorials by name, wherever its release keeps it
QString tutorialFile(const QString &bashrc, const QString &name) {
  const QString root = QDir::cleanPath(QFileInfo(bashrc).absolutePath() + "/..");
  QDirIterator it(root + "/tutorials", {name}, QDir::Files, QDirIterator::Subdirectories);
  return it.hasNext() ? it.next() : QString();
}

struct Importer {
  explicit Importer(const QString &bashrc) {
    runner.setFoamBashrc(bashrc);
    workflow.setInstallation(bashrc);
    QObject::connect(&workflow, &MeshWorkflow::errorOccurred, [this](const QString &message) { errors << message; });
  }
  // The cells of the mesh made, or -1 with the errors
  qint64 import(const QString &format, const QString &file, double scale = 1, const QString &options = {}) {
    errors.clear();
    workflow.cleanMesh();
    workflow.importMesh(format, file, scale, options);
    if (!pumpUntil([&] { return !workflow.isBusy(); }, 120000) || !errors.isEmpty())
      return -1;
    return PolyMeshFiles::caseCells(project.caseDirectory());
  }
  // Runs one of OpenFOAM's programs in the project's case, as exports do
  bool run(const QString &program, const QStringList &arguments = {}) {
    return runner.run(program, arguments, project.caseDirectory())
           && pumpUntil([&] { return !runner.isRunning(); }, 120000)
           && runner.state() == FoamJobRunner::State::Completed;
  }

  QTemporaryDir dir;
  ProjectManager project;
  FoamJobRunner runner;
  MeshWorkflow workflow{&project, &runner};
  QStringList errors;
};

void importsTheSamples(Importer &importer, const QString &bashrc, bool openCfd) {
  // The box of tests/meshes, written by Gmsh (box.geo) and converted from its mesh
  struct Sample {
    const char *format;
    QString file;
    qint64 cells;
    QString options;
  };
  const QList<Sample> samples = {
      {"gmsh", kMeshes + "/box22.msh", 24, {}},
      {"ideasUnv", kMeshes + "/box.unv", 24, {}},
      {"gambit", kMeshes + "/box.neu", 24, {}},
      {"tetgen", kMeshes + "/box.ele", 24, {}},
      {"netgen", kMeshes + "/box.neutral", 24, {}},
      {"adventure", kMeshes + "/box.adv", 24, {}},
      {"plot3d", kMeshes + "/box.xyz", 12, {}},
      {"fluent", tutorialFile(bashrc, "elbow.msh"), 918, {}},
      {"ansys", tutorialFile(bashrc, "flange.ans"), 5712, {}},
      {"kiva", tutorialFile(bashrc, "otape17"), 27544, {}},
      // A blockMeshDict, copied into the case for blockMesh: damBreak's tank
      {"blockMesh", QStringLiteral(STORM_EXAMPLES_DIR) + "/damBreak/case/system/blockMeshDict", 2268, {}},
  };
  for (const Sample &sample : samples) {
    ASSERT_FALSE(sample.file.isEmpty()) << sample.format;
    EXPECT_EQ(importer.import(sample.format, sample.file, 1, sample.options), sample.cells)
        << sample.format << ": " << importer.errors.join('\n').toStdString();
  }
  // Gmsh's format 4.1: OpenCFD's converter reads it, the Foundation's stops
  EXPECT_EQ(importer.import("gmsh", kMeshes + "/box.msh"), openCfd ? 24 : -1);

  // From a path OpenFOAM cannot read, a set of files is copied whole
  const QString spaced = importer.dir.filePath("with space");
  QDir().mkpath(spaced);
  for (const char *extension : {"node", "ele", "face"})
    QFile::copy(kMeshes + "/box." + extension, spaced + "/box." + extension);
  EXPECT_EQ(importer.import("tetgen", spaced + "/box.node"), 24) << importer.errors.join('\n').toStdString();
  const QByteArray boundary = readFile(importer.project.caseDirectory() + "/constant/polyMesh/boundary");
  EXPECT_TRUE(boundary.contains("patch")) << boundary.toStdString();

  // Exported from a mesh STORM made: Fluent's 3-D format in both, and in OpenCFD's
  // releases the formats it writes
  ASSERT_TRUE(importer.project.newProject(importer.dir.path(), "source", "simpleFoam"));
  importer.workflow.setStlBounds({{"part", QVariantList{0, 1, 0, 1, 0, 1}}});
  importer.workflow.generateMesh();
  ASSERT_TRUE(pumpUntil([&] { return !importer.workflow.isBusy(); }, 60000));
  const qint64 cells = PolyMeshFiles::caseCells(importer.project.caseDirectory());
  ASSERT_GT(cells, 0);
  ASSERT_TRUE(importer.run("foamMeshToFluent"));
  const QString exports = importer.dir.filePath("exports");
  QDir().mkpath(exports);
  const QString source = importer.project.caseDirectory();
  QFile::copy(source + "/fluentInterface/case.msh", exports + "/fluent.msh");
  if (openCfd) {
    ASSERT_TRUE(importer.run("foamToStarMesh"));
    ASSERT_TRUE(importer.run("foamToFireMesh"));
    ASSERT_TRUE(importer.run("foamToEnsight"));
    for (const char *extension : {"vrt", "cel", "bnd"})
      QFile::copy(source + "/meshExport." + extension, exports + "/star." + extension);
    QFile::copy(source + "/meshExport.fpmb", exports + "/fire.fpmb");
    QFile::copy(source + "/EnSight/data/constant/geometry", exports + "/ensight.geo");
  }
  ASSERT_TRUE(importer.project.newProject(importer.dir.path(), "converted", "simpleFoam"));
  EXPECT_EQ(importer.import("fluent3D", exports + "/fluent.msh"), cells) << importer.errors.join('\n').toStdString();
  if (openCfd) {
    EXPECT_EQ(importer.import("star4", exports + "/star.vrt", 1), cells) << importer.errors.join('\n').toStdString();
    EXPECT_EQ(importer.import("fire", exports + "/fire.fpmb"), cells) << importer.errors.join('\n').toStdString();
    EXPECT_EQ(importer.import("ensight", exports + "/ensight.geo"), cells) << importer.errors.join('\n').toStdString();
  }
}

} // namespace

// Set STORM_TEST_BASHRC to an OpenCFD installation's etc/bashrc
TEST(MeshImportInstallTest, OpenCfdConvertersMakeMeshes) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  Importer importer(bashrc);
  ASSERT_TRUE(importer.project.newProject(importer.dir.path(), "imported", "simpleFoam"));
  importsTheSamples(importer, bashrc, true);
  // Neither converter of the Foundation's STAR-CD v3 files is offered
  for (const QVariant &entry : importer.workflow.meshImportFormats()) {
    const QVariantMap map = entry.toMap();
    if (map["id"] == "samm" || map["id"] == "star3")
      EXPECT_FALSE(map["available"].toBool());
  }
}

// Set STORM_TEST_FOUNDATION_BASHRC to a Foundation installation's (11 or later) etc/bashrc
TEST(MeshImportInstallTest, FoundationConvertersMakeMeshes) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  Importer importer(bashrc);
  ASSERT_TRUE(importer.project.newProject(importer.dir.path(), "imported", "simpleFoam"));
  // nacaAirfoil's pro-STAR files, gzipped as the tutorial keeps them
  const QString vertices = tutorialFile(bashrc, "nacaAirfoil.vrt.gz");
  ASSERT_FALSE(vertices.isEmpty());
  EXPECT_EQ(importer.import("star3", vertices), 40000) << importer.errors.join('\n').toStdString();
  EXPECT_EQ(importer.import("samm", vertices), 40000) << importer.errors.join('\n').toStdString();
  for (const QVariant &entry : importer.workflow.meshImportFormats()) {
    const QVariantMap map = entry.toMap();
    if (map["id"] == "ensight" || map["id"] == "fire")
      EXPECT_FALSE(map["available"].toBool());
  }
  importsTheSamples(importer, bashrc, false);
}
