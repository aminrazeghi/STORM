#include "FakeFoamInstall.h"
#include "cfdengine/FoamJobRunner.h"

#include <QTemporaryDir>

#include <gtest/gtest.h>

class FoamJobRunnerTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_case.isValid());
    m_runner.setFoamBashrc(m_install.bashrc());
    QObject::connect(&m_runner, &FoamJobRunner::outputReceived,
                     [this](const QString &text) { m_output += text; });
  }

  bool waitUntilDone(int timeout_ms = 5000) {
    return pumpUntil([&] { return !m_runner.isRunning(); }, timeout_ms);
  }

  QByteArray readLog() const {
    QFile log(m_runner.logFilePath());
    return log.open(QIODevice::ReadOnly) ? log.readAll() : QByteArray();
  }

  FakeFoamInstall m_install;
  QTemporaryDir m_case;
  FoamJobRunner m_runner;
  QString m_output;
};

TEST_F(FoamJobRunnerTest, StartsIdle) {
  EXPECT_EQ(m_runner.state(), FoamJobRunner::State::Idle);
}

TEST_F(FoamJobRunnerTest, CompletedJobRunsInCaseDirectoryAndWritesLog) {
  m_install.addProgram("tool", "echo \"cwd=$(pwd) args=$* version=$WM_PROJECT_VERSION\"\n");

  ASSERT_TRUE(m_runner.run("tool", {"-help"}, m_case.path()));
  EXPECT_EQ(m_runner.state(), FoamJobRunner::State::Running);
  ASSERT_TRUE(waitUntilDone());

  EXPECT_EQ(m_runner.state(), FoamJobRunner::State::Completed);
  EXPECT_EQ(m_runner.exitCode(), 0);
  EXPECT_TRUE(m_runner.errorString().isEmpty());
  const QString expected = "cwd=" + QFileInfo(m_case.path()).canonicalFilePath() +
                           " args=-help version=v2306";
  EXPECT_TRUE(m_output.contains(expected)) << m_output.toStdString();
  EXPECT_TRUE(m_output.contains("$ tool -help"));
  EXPECT_TRUE(m_output.contains("─── exit 0"));

  EXPECT_TRUE(m_runner.logFilePath().startsWith(m_case.path() + "/logs/tool-"));
  EXPECT_EQ(QString::fromLocal8Bit(readLog()), m_output);
}

TEST_F(FoamJobRunnerTest, SeparateRunsKeepSeparateLogs) {
  m_install.addProgram("tool", "exit 0\n");

  ASSERT_TRUE(m_runner.run("tool", {}, m_case.path()));
  ASSERT_TRUE(waitUntilDone());
  const QString first = m_runner.logFilePath();
  ASSERT_TRUE(m_runner.run("tool", {}, m_case.path()));
  ASSERT_TRUE(waitUntilDone());

  EXPECT_NE(m_runner.logFilePath(), first);
  EXPECT_TRUE(QFile::exists(first));
}

TEST_F(FoamJobRunnerTest, NonZeroExitIsFailed) {
  m_install.addProgram("tool", "echo oops >&2\nexit 3\n");

  ASSERT_TRUE(m_runner.run("tool", {}, m_case.path()));
  ASSERT_TRUE(waitUntilDone());

  EXPECT_EQ(m_runner.state(), FoamJobRunner::State::Failed);
  EXPECT_EQ(m_runner.exitCode(), 3);
  EXPECT_TRUE(m_runner.errorString().contains("exit code 3"));
  EXPECT_TRUE(readLog().contains("oops"));
}

TEST_F(FoamJobRunnerTest, CrashIsFailed) {
  m_install.addProgram("tool", "kill -SEGV $$\n");

  ASSERT_TRUE(m_runner.run("tool", {}, m_case.path()));
  ASSERT_TRUE(waitUntilDone());

  EXPECT_EQ(m_runner.state(), FoamJobRunner::State::Failed);
  EXPECT_TRUE(m_runner.errorString().contains("crashed before writing anything"));
}

TEST_F(FoamJobRunnerTest, ACrashAfterOutputIsJustACrash) {
  m_install.addProgram("tool", "echo started\nkill -SEGV $$\n");

  ASSERT_TRUE(m_runner.run("tool", {}, m_case.path()));
  ASSERT_TRUE(waitUntilDone());

  EXPECT_EQ(m_runner.errorString(), "tool crashed.");
}

TEST_F(FoamJobRunnerTest, UnknownProgramIsFailed) {
  ASSERT_TRUE(m_runner.run("notAProgram", {}, m_case.path()));
  ASSERT_TRUE(waitUntilDone());

  EXPECT_EQ(m_runner.state(), FoamJobRunner::State::Failed);
  EXPECT_TRUE(m_runner.errorString().contains("Could not start notAProgram"));
}

TEST_F(FoamJobRunnerTest, MissingInstallationIsFailed) {
  m_runner.setFoamBashrc(QString());

  m_runner.run("tool", {}, m_case.path());

  EXPECT_EQ(m_runner.state(), FoamJobRunner::State::Failed);
  EXPECT_TRUE(m_output.contains("[error] No OpenFOAM installation is set"));
}

TEST_F(FoamJobRunnerTest, MissingCaseDirectoryIsFailed) {
  m_install.addProgram("tool", "exit 0\n");

  m_runner.run("tool", {}, m_case.path() + "/missing");

  EXPECT_EQ(m_runner.state(), FoamJobRunner::State::Failed);
  EXPECT_TRUE(m_runner.errorString().contains("does not exist"));
}

TEST_F(FoamJobRunnerTest, CancelEndsJob) {
  m_install.addProgram("tool", "echo started\nexec sleep 30\n");

  ASSERT_TRUE(m_runner.run("tool", {}, m_case.path()));
  ASSERT_TRUE(pumpUntil([&] { return m_output.contains("started"); }));
  m_runner.cancel();
  ASSERT_TRUE(waitUntilDone());

  EXPECT_EQ(m_runner.state(), FoamJobRunner::State::Cancelled);
  EXPECT_TRUE(readLog().contains("cancelled"));
}

TEST_F(FoamJobRunnerTest, CancelKillsJobThatIgnoresTerminate) {
  m_install.addProgram("tool", "trap '' TERM\necho started\nwhile true; do sleep 1; done\n");

  ASSERT_TRUE(m_runner.run("tool", {}, m_case.path()));
  ASSERT_TRUE(pumpUntil([&] { return m_output.contains("started"); }));
  m_runner.cancel();

  EXPECT_TRUE(waitUntilDone(10000));
  EXPECT_EQ(m_runner.state(), FoamJobRunner::State::Cancelled);
}

TEST_F(FoamJobRunnerTest, SecondRunIsRefusedAndFirstKeepsRunning) {
  m_install.addProgram("tool", "echo started\nexec sleep 30\n");

  ASSERT_TRUE(m_runner.run("tool", {}, m_case.path()));
  ASSERT_TRUE(pumpUntil([&] { return m_output.contains("started"); }));

  EXPECT_FALSE(m_runner.run("other", {}, m_case.path()));
  EXPECT_TRUE(m_runner.isRunning());
  EXPECT_TRUE(m_output.contains("still running"));
}

TEST_F(FoamJobRunnerTest, EmptyWorkingDirectoryRunsWithoutLog) {
  m_install.addProgram("tool", "exit 0\n");

  ASSERT_TRUE(m_runner.run("tool"));
  ASSERT_TRUE(waitUntilDone());

  EXPECT_EQ(m_runner.state(), FoamJobRunner::State::Completed);
  EXPECT_TRUE(m_runner.logFilePath().isEmpty());
}

TEST_F(FoamJobRunnerTest, CaseInAPathWithSpacesFailsWithAClearMessage) {
  m_install.addPrograms({"tool"});
  const QString caseDir = m_case.filePath("with space");
  QDir().mkpath(caseDir);

  ASSERT_TRUE(m_runner.run("tool", {}, caseDir));

  EXPECT_EQ(m_runner.state(), FoamJobRunner::State::Failed);
  EXPECT_TRUE(m_runner.errorString().contains("contains spaces")) << m_runner.errorString().toStdString();
}

// Set STORM_TEST_BASHRC to an installed OpenFOAM's etc/bashrc to run this
TEST(FoamJobRunnerInstallTest, RunsBlockMeshFromRealInstallation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";

  QTemporaryDir caseDir;
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  ASSERT_TRUE(runner.run("blockMesh", {"-help"}, caseDir.path()));
  ASSERT_TRUE(pumpUntil([&] { return !runner.isRunning(); }, 30000));

  EXPECT_EQ(runner.state(), FoamJobRunner::State::Completed)
      << runner.errorString().toStdString();
  QFile log(runner.logFilePath());
  ASSERT_TRUE(log.open(QIODevice::ReadOnly));
  EXPECT_TRUE(log.readAll().contains("Usage: blockMesh"));
}
