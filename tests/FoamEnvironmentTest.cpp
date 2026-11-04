#include "FakeFoamInstall.h"
#include "cfdengine/FoamEnvironment.h"
#include "cfdengine/solvers/ForkAdapter.h"

#include <QProcess>

#include <gtest/gtest.h>

class FoamEnvironmentTest : public ::testing::Test {
protected:
  void SetUp() override {
    m_install.addProgram("fakeSolver", "echo \"args=$* version=$WM_PROJECT_VERSION\"\n");
    m_install.addProgram("mpirun", "echo \"mpirun args=$*\"\n");
  }
  FakeFoamInstall m_install;
};

TEST_F(FoamEnvironmentTest, CapturesEnvironmentFromBashrc) {
  const FoamEnvironment foam(m_install.bashrc());

  ASSERT_TRUE(foam.found()) << foam.error().toStdString();
  EXPECT_EQ(foam.root(), m_install.root());
  EXPECT_EQ(foam.variant(), FoamEnvironment::Variant::Esi);
  EXPECT_EQ(foam.version(), QVersionNumber(2306));
  EXPECT_EQ(foam.foamEtcPath(), m_install.root() + "/etc");
  EXPECT_FALSE(foam.supportForFoamRun());
}

TEST_F(FoamEnvironmentTest, ResolvesProgramPaths) {
  const FoamEnvironment foam(m_install.bashrc());

  EXPECT_EQ(foam.programPath("fakeSolver"), m_install.root() + "/bin/fakeSolver");
  EXPECT_TRUE(foam.programPath("notAProgram").isEmpty());
}

TEST_F(FoamEnvironmentTest, AcceptsInstallationDirectory) {
  EXPECT_TRUE(FoamEnvironment(m_install.root()).found());
}

TEST_F(FoamEnvironmentTest, ReportsMissingBashrc) {
  const FoamEnvironment foam(m_install.root() + "/missing");

  EXPECT_FALSE(foam.found());
  EXPECT_FALSE(foam.error().isEmpty());
  EXPECT_FALSE(FoamEnvironment(QString()).found());
}

TEST_F(FoamEnvironmentTest, ReportsBashrcThatDoesNotSetUpOpenFoam) {
  QFile other(m_install.root() + "/other");
  ASSERT_TRUE(other.open(QIODevice::WriteOnly));
  other.write("export SOMETHING=1\n");
  other.close();

  EXPECT_FALSE(FoamEnvironment(other.fileName()).found());
}

TEST_F(FoamEnvironmentTest, StartRunsProgramInEnvironment) {
  const FoamEnvironment foam(m_install.bashrc());
  ASSERT_TRUE(foam.found());

  QProcess process;
  const QString line = foam.start(&process, {"fakeSolver", {"-case", "a"}});

  ASSERT_TRUE(process.waitForFinished(5000));
  EXPECT_EQ(line, QStringLiteral("fakeSolver -case a"));
  EXPECT_EQ(process.readAllStandardOutput().trimmed(), QByteArray("args=-case a version=v2306"));
}

TEST_F(FoamEnvironmentTest, StartRunsParallelCommandUnderMpirun) {
  const FoamEnvironment foam(m_install.bashrc());
  ASSERT_TRUE(foam.found());

  QProcess process;
  const QString line = foam.start(&process, {"fakeSolver", {"-parallel"}, 4});

  ASSERT_TRUE(process.waitForFinished(5000));
  EXPECT_EQ(line, QStringLiteral("mpirun --oversubscribe -np 4 fakeSolver -parallel"));
  const QByteArray expected = "mpirun args=--oversubscribe -np 4 " +
                              (m_install.root() + "/bin/fakeSolver").toLocal8Bit() + " -parallel";
  EXPECT_EQ(process.readAllStandardOutput().trimmed(), expected);
}

TEST(FoamInstallationProblemTest, AcceptsCompleteEsiInstallation) {
  FakeFoamInstall install;
  install.addPrograms({"blockMesh", "snappyHexMesh", "surfaceFeatureExtract", "surfaceCheck", "surfaceTransformPoints", "surfacePatch", "surfaceClean", "surfaceSubset", "decomposePar", "reconstructParMesh", "checkMesh", "simpleFoam"});

  EXPECT_EQ(foamInstallationProblem(FoamEnvironment(install.bashrc())), QString());
}

TEST(FoamInstallationProblemTest, ReportsMissingProgramsAsIncomplete) {
  FakeFoamInstall install;
  install.addPrograms({"blockMesh", "checkMesh"});

  const QString problem = foamInstallationProblem(FoamEnvironment(install.bashrc()));

  EXPECT_TRUE(problem.startsWith("Incomplete OpenFOAM")) << problem.toStdString();
  EXPECT_TRUE(problem.contains("snappyHexMesh, surfaceFeatureExtract, surfaceCheck, surfaceTransformPoints, surfacePatch, surfaceClean, surfaceSubset, decomposePar, reconstructParMesh, simpleFoam"));
}

TEST(FoamInstallationProblemTest, ReportsFoundationReleaseAsUnsupported) {
  FakeFoamInstall install("12");
  install.addPrograms({"blockMesh", "snappyHexMesh", "surfaceFeatureExtract", "surfaceCheck", "surfaceTransformPoints", "surfacePatch", "surfaceClean", "surfaceSubset", "decomposePar", "reconstructParMesh", "checkMesh"});

  const QString problem = foamInstallationProblem(FoamEnvironment(install.bashrc()));

  EXPECT_TRUE(problem.startsWith("Unsupported OpenFOAM")) << problem.toStdString();
}

TEST(FoamInstallationProblemTest, ReportsMissingBashrc) {
  EXPECT_TRUE(foamInstallationProblem(FoamEnvironment("/nonexistent/etc/bashrc")).contains("not found"));
}

TEST(FoamEnvironmentWindowsLayoutTest, FindsProgramsAndVersionWithoutABashrc) {
  QTemporaryDir dir;
  const QString root = dir.filePath("OpenFOAM-v2606");
  const QString bin = root + "/platforms/linux64MingwDPInt32Opt/bin";
  QDir().mkpath(bin);
  QFile program(bin + "/blockMesh.exe");
  ASSERT_TRUE(program.open(QIODevice::WriteOnly));
  program.close();

  const FoamEnvironment foam(root, FoamEnvironment::Layout::Windows);

  ASSERT_TRUE(foam.found()) << foam.error().toStdString();
  EXPECT_EQ(foam.root(), root);
  EXPECT_EQ(foam.variant(), FoamEnvironment::Variant::Esi);
  EXPECT_EQ(foam.version(), QVersionNumber(2606));
  EXPECT_EQ(foam.foamAppBin(), bin);
}

TEST(FoamEnvironmentWindowsLayoutTest, VersionComesFromApiInfoUnderAnotherDirectoryName) {
  QTemporaryDir dir;
  const QString bin = dir.path() + "/platforms/any/bin";
  QDir().mkpath(bin);
  QDir(dir.path()).mkpath("META-INFO");
  QFile program(bin + "/blockMesh.exe");
  ASSERT_TRUE(program.open(QIODevice::WriteOnly));
  program.close();
  QFile info(dir.filePath("META-INFO/api-info"));
  ASSERT_TRUE(info.open(QIODevice::WriteOnly));
  info.write("api=2412\n");
  info.close();

  EXPECT_EQ(FoamEnvironment(dir.path(), FoamEnvironment::Layout::Windows).version(), QVersionNumber(2412));
}

TEST(FoamEnvironmentWindowsLayoutTest, DirectoryWithoutProgramsIsNotFound) {
  QTemporaryDir dir;
  const FoamEnvironment foam(dir.path(), FoamEnvironment::Layout::Windows);
  EXPECT_FALSE(foam.found());
  EXPECT_FALSE(foam.error().isEmpty());
}
