#include "ShellRunner.h"
#include "cfdengine/FoamEnvironment.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>

#include <functional>

#include <gtest/gtest.h>

namespace {

bool waitFor(std::function<bool()> predicate, int timeout_ms = 5000) {
  QDeadlineTimer deadline(timeout_ms);
  while (!predicate()) {
    if (deadline.hasExpired())
      return false;
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
  }
  return true;
}

void writeExecutable(const QString &path, const QByteArray &contents) {
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write(contents);
  file.close();
  file.setPermissions(file.permissions() | QFile::ExeOwner);
}

} // namespace

// A small installation on disk: a real bashrc, sourced by a real bash, and real
// executables that report what they received.
class FoamEnvironmentTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_install.isValid());
    const QDir root(m_install.path());
    ASSERT_TRUE(root.mkpath("etc"));
    ASSERT_TRUE(root.mkpath("bin"));

    QFile bashrc(root.filePath("etc/bashrc"));
    ASSERT_TRUE(bashrc.open(QIODevice::WriteOnly));
    bashrc.write("[ $# -eq 0 ] || exit 1\n"
                 "export WM_PROJECT_DIR=\"" + root.path().toLocal8Bit() + "\"\n"
                 "export WM_PROJECT_VERSION=v2306\n"
                 "export FOAM_ETC=\"$WM_PROJECT_DIR/etc\"\n"
                 "export FOAM_APPBIN=\"$WM_PROJECT_DIR/bin\"\n"
                 "export PATH=\"$FOAM_APPBIN:$PATH\"\n"
                 "export MULTILINE=$'first\\nsecond'\n"
                 "echo noise\n");
    bashrc.close();

    writeExecutable(root.filePath("bin/fakeSolver"),
                    "#!/bin/sh\n"
                    "echo \"args=$* version=$WM_PROJECT_VERSION\"\n");
    writeExecutable(root.filePath("bin/mpirun"),
                    "#!/bin/sh\n"
                    "echo \"mpirun args=$*\"\n");
    writeExecutable(root.filePath("bin/fakeLongSolver"),
                    "#!/bin/sh\n"
                    "echo started\n"
                    "exec sleep 30\n");
  }

  QString bashrcPath() const { return m_install.filePath("etc/bashrc"); }

  QTemporaryDir m_install;
};

TEST_F(FoamEnvironmentTest, CapturesEnvironmentFromBashrc) {
  const FoamEnvironment foam(bashrcPath());

  ASSERT_TRUE(foam.found()) << foam.error().toStdString();
  EXPECT_EQ(foam.root(), m_install.path());
  EXPECT_EQ(foam.variant(), FoamEnvironment::Variant::Esi);
  EXPECT_EQ(foam.version(), QVersionNumber(2306));
  EXPECT_EQ(foam.foamEtcPath(), m_install.filePath("etc"));
  EXPECT_FALSE(foam.supportForFoamRun());
}

TEST_F(FoamEnvironmentTest, AcceptsInstallationDirectory) {
  EXPECT_TRUE(FoamEnvironment(m_install.path()).found());
}

TEST_F(FoamEnvironmentTest, ReportsMissingBashrc) {
  const FoamEnvironment foam(m_install.filePath("missing"));

  EXPECT_FALSE(foam.found());
  EXPECT_FALSE(foam.error().isEmpty());
  EXPECT_FALSE(FoamEnvironment(QString()).found());
}

TEST_F(FoamEnvironmentTest, ReportsBashrcThatDoesNotSetUpOpenFoam) {
  const QString other = m_install.filePath("other");
  writeExecutable(other, "export SOMETHING=1\n");

  EXPECT_FALSE(FoamEnvironment(other).found());
}

TEST_F(FoamEnvironmentTest, StartRunsProgramInEnvironment) {
  const FoamEnvironment foam(bashrcPath());
  ASSERT_TRUE(foam.found());

  QProcess process;
  const QString line = foam.start(&process, {"fakeSolver", {"-case", "a"}});

  ASSERT_TRUE(process.waitForFinished(5000));
  EXPECT_EQ(line, QStringLiteral("fakeSolver -case a"));
  EXPECT_EQ(process.readAllStandardOutput().trimmed(),
            QByteArray("args=-case a version=v2306"));
}

TEST_F(FoamEnvironmentTest, StartRunsParallelCommandUnderMpirun) {
  const FoamEnvironment foam(bashrcPath());
  ASSERT_TRUE(foam.found());

  QProcess process;
  const QString line = foam.start(&process, {"fakeSolver", {"-parallel"}, 4});

  ASSERT_TRUE(process.waitForFinished(5000));
  EXPECT_EQ(line, QStringLiteral("mpirun --oversubscribe -np 4 fakeSolver -parallel"));
  const QByteArray expected = "mpirun args=--oversubscribe -np 4 " +
                              m_install.filePath("bin/fakeSolver").toLocal8Bit() + " -parallel";
  EXPECT_EQ(process.readAllStandardOutput().trimmed(), expected);
}

TEST_F(FoamEnvironmentTest, ShellRunnerRunsFoamProgram) {
  ShellRunner runner;
  runner.setFoamBashrc(bashrcPath());

  runner.runFoam("fakeSolver", {"-help"});

  ASSERT_TRUE(waitFor([&] { return runner.output().contains("─── exit 0"); }));
  EXPECT_TRUE(runner.output().contains("$ fakeSolver -help"));
  EXPECT_TRUE(runner.output().contains("args=-help version=v2306"));
}

TEST_F(FoamEnvironmentTest, ShellRunnerPlainCommandDoesNotKeepFoamEnvironment) {
  ShellRunner runner;
  runner.setFoamBashrc(bashrcPath());
  runner.runFoam("fakeSolver");
  ASSERT_TRUE(waitFor([&] { return runner.output().contains("─── exit 0"); }));

  runner.clear();
  runner.run("echo \"version=[$WM_PROJECT_VERSION]\"");

  ASSERT_TRUE(waitFor([&] { return runner.output().contains("─── exit 0"); }));
  EXPECT_TRUE(runner.output().contains(
      QStringLiteral("version=[%1]").arg(qEnvironmentVariable("WM_PROJECT_VERSION"))));
}

TEST_F(FoamEnvironmentTest, ShellRunnerReportsMissingInstallation) {
  ShellRunner runner;

  runner.runFoam("fakeSolver");

  EXPECT_TRUE(runner.output().contains("[error] No OpenFOAM installation is set"));
  EXPECT_FALSE(runner.isRunning());
}

TEST_F(FoamEnvironmentTest, ShellRunnerReportsUnknownProgram) {
  ShellRunner runner;
  runner.setFoamBashrc(bashrcPath());

  runner.runFoam("notAnOpenFoamProgram");

  EXPECT_TRUE(runner.output().contains("[error] Failed to start process"));
  EXPECT_FALSE(runner.isRunning());
}

TEST_F(FoamEnvironmentTest, ShellRunnerStopEndsFoamProgram) {
  ShellRunner runner;
  runner.setFoamBashrc(bashrcPath());
  runner.runFoam("fakeLongSolver");
  ASSERT_TRUE(waitFor([&] { return runner.output().contains("started"); }));

  runner.stop();

  EXPECT_TRUE(waitFor([&] { return !runner.isRunning(); }));
}

// Set RYUJIN_TEST_BASHRC to an installed OpenFOAM's etc/bashrc to run this
TEST(FoamEnvironmentInstallTest, RunsBlockMeshFromRealInstallation) {
  const QString bashrc = qEnvironmentVariable("RYUJIN_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "RYUJIN_TEST_BASHRC is not set";

  ShellRunner runner;
  runner.setFoamBashrc(bashrc);
  runner.runFoam("blockMesh", {"-help"});

  ASSERT_TRUE(waitFor([&] {
    return runner.output().contains("─── exit") || runner.output().contains("[error]");
  }, 30000));
  EXPECT_TRUE(runner.output().contains("─── exit 0")) << runner.output().toStdString();
  EXPECT_TRUE(runner.output().contains("Usage: blockMesh"));
}
