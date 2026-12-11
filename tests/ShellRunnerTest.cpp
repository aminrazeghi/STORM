#include "ShellRunner.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QLocale>

#include <gtest/gtest.h>

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

/** Pump the Qt event loop until predicate() returns true or timeout_ms elapses.
 */
static bool waitFor(std::function<bool()> predicate, int timeout_ms = 5000) {
  QDeadlineTimer deadline(timeout_ms);
  while (!predicate()) {
    if (deadline.hasExpired())
      return false;
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
  }
  return true;
}

// ---------------------------------------------------------------------------
// Fixture — creates a fresh ShellRunner for each test
// ---------------------------------------------------------------------------
class ShellRunnerTest : public ::testing::Test {
protected:
  void SetUp() override { runner = new ShellRunner(); }
  void TearDown() override {
    delete runner;
    runner = nullptr;
  }
  ShellRunner *runner = nullptr;
};

// ---------------------------------------------------------------------------
// 1. Basic echo — stdout appears in output
// ---------------------------------------------------------------------------
TEST_F(ShellRunnerTest, RunEcho) {
  runner->run("echo hello");
  ASSERT_TRUE(waitFor([&] { return runner->output().contains("hello"); }));
}

// ---------------------------------------------------------------------------
// 2. Multi-line stdout
// ---------------------------------------------------------------------------
TEST_F(ShellRunnerTest, RunMultipleLines) {
  runner->run("printf 'alpha\\nbeta\\ngamma\\n'");
  ASSERT_TRUE(waitFor([&] {
    const QString out = runner->output();
    return out.contains("alpha") && out.contains("beta") &&
           out.contains("gamma");
  }));
}

// ---------------------------------------------------------------------------
// 3. Stderr is captured and prefixed with [err]
// ---------------------------------------------------------------------------
TEST_F(ShellRunnerTest, RunStderr) {
  // Use a command that produces only stderr output so we know [err] is from it
  runner->run("echo this_is_an_error 1>&2");
  // Wait until the [err]-prefixed text appears (stderr slot may fire slightly
  // after stdout/finish signals, so we wait for the prefix explicitly)
  ASSERT_TRUE(waitFor([&] {
    return runner->output().contains("[err]") &&
           runner->output().contains("this_is_an_error");
  })) << "stderr output with [err] prefix not found. Got: "
      << runner->output().toStdString();
}

// ---------------------------------------------------------------------------
// 4. isRunning() reflects process state
// ---------------------------------------------------------------------------
TEST_F(ShellRunnerTest, IsRunning) {
  // Before run, not running
  EXPECT_FALSE(runner->isRunning());

  runner->run("sleep 5");
  // After start, should be running
  ASSERT_TRUE(waitFor([&] { return runner->isRunning(); }, 2000));

  runner->stop();
  // After stop, should become not-running
  ASSERT_TRUE(waitFor([&] { return !runner->isRunning(); }, 2000));
}

// ---------------------------------------------------------------------------
// 5. stop() kills a long-running process promptly
// ---------------------------------------------------------------------------
TEST_F(ShellRunnerTest, Stop) {
  runner->run("sleep 30");
  ASSERT_TRUE(waitFor([&] { return runner->isRunning(); }, 2000));

  runner->stop();
  ASSERT_TRUE(waitFor([&] { return !runner->isRunning(); }, 3000))
      << "Process did not stop within 3 s after stop()";
}

// ---------------------------------------------------------------------------
// 6. clear() resets the output string
// ---------------------------------------------------------------------------
TEST_F(ShellRunnerTest, Clear) {
  runner->run("echo before_clear");
  ASSERT_TRUE(
      waitFor([&] { return runner->output().contains("before_clear"); }));

  runner->clear();
  EXPECT_TRUE(runner->output().isEmpty());
}

// ---------------------------------------------------------------------------
// 7. Long-running iterative solver simulation (like simpleFoam / pimpleFoam)
//
//    This test verifies that ShellRunner can handle commands that stay alive
//    for a long time and stream output incrementally. It mimics an OpenFOAM
//    solver by printing iteration updates.
//
//    We verify:
//      - The initial header is streamed immediately.
//      - Output is collected while the process is still running.
//      - The process can be interrupted mid-run via stop().
// ---------------------------------------------------------------------------
TEST_F(ShellRunnerTest, LongRunningSimulatedSolver) {
  // Use a delay that is long enough to be "in progress" but short enough for
  // CI. The test would also pass with "sleep 20" because it stops early.
  constexpr int ITER_DELAY_MS = 1000;

  // Build a script that mimics OpenFOAM stdout.
  // Note: We use 'unbuffered' echo or multiple commands to ensure sh flushes.
  QString script;
  script += "echo 'Build: simpleFoam solver started'; ";
  script += "echo 'nProcs: 1'; ";
  // 3 iterations, each sleeping for 1 second.
  for (int i = 1; i <= 3; ++i) {
    script += QString("sleep %20; ").arg(ITER_DELAY_MS / 1000);
    script += QString("echo 'Time = %1'; ").arg(i);
    script += "echo 'Iterating...'; ";
  }
  script += "echo 'Finalised'";

  runner->run(script);

  // 1. Verify process started
  EXPECT_TRUE(runner->isRunning()) << "Process failed to start!";

  // 2. Verify header arrives quickly.
  // We check for "\nBuild:" to ensure it's the actual output line, not the
  // command echo.
  ASSERT_TRUE(waitFor(
      [&] {
        return runner->output().contains("\nBuild: simpleFoam solver started");
      },
      2000))
      << "Actual process output not received. Output: "
      << runner->output().toStdString();

  // 3. Verify we are still running
  EXPECT_TRUE(runner->isRunning());

  // 4. Wait for the first iteration to be printed
  // Again, check for "\nTime = 1" to distinguish from the script header.
  ASSERT_TRUE(waitFor([&] { return runner->output().contains("\nTime = 1"); },
                      ITER_DELAY_MS + 2000))
      << "First iteration 'Time = 1' output not received. Output: "
      << runner->output().toStdString();

  // 5. Verify we are STILL running (iteration 2 and 3 are yet to come)
  EXPECT_TRUE(runner->isRunning());
  EXPECT_FALSE(runner->output().contains("\nFinalised"));

  // 6. Interrupt the solver mid-run (like a user pressing Cancel)
  runner->stop();

  // 7. Verify it stopped promptly
  ASSERT_TRUE(waitFor([&] { return !runner->isRunning(); }, 2000))
      << "Process did not stop within 2s after stop()";

  // 8. Final check: the output we got is still there, and it was NOT finished
  EXPECT_TRUE(runner->output().contains("\nTime = 1"));
  EXPECT_FALSE(runner->output().contains("\nFinalised"))
      << "Test failed: Solver ran to completion despite stop() call.";
}

// ---------------------------------------------------------------------------
// main — hands argv to QCoreApplication so Qt event loop works
// ---------------------------------------------------------------------------
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

// ---------------------------------------------------------------------------
// The Console's text arrives in batches, not a signal per piece, and only the last
// kKeptChars are kept, cut at a line, the front reported as it goes
// ---------------------------------------------------------------------------
TEST_F(ShellRunnerTest, OutputIsPassedOnInBatchesAndKeptWithinItsLimit) {
  QStringList batches;
  qsizetype trimmed = 0;
  QObject::connect(runner, &ShellRunner::outputAppended, [&](const QString &text) { batches << text; });
  QObject::connect(runner, &ShellRunner::outputTrimmed, [&](int count) { trimmed += count; });
  for (int i = 0; i < 1000; ++i)
    runner->appendLog(QStringLiteral("line %1\n").arg(i));
  // At once in output(), passed on together
  EXPECT_TRUE(runner->output().endsWith("line 999\n"));
  EXPECT_TRUE(batches.isEmpty());
  ASSERT_TRUE(waitFor([&] { return !batches.isEmpty(); }));
  EXPECT_EQ(batches.size(), 1);
  EXPECT_TRUE(batches.first().startsWith("line 0\n"));
  EXPECT_TRUE(batches.first().endsWith("line 999\n"));

  // Past the limit, the front goes at a line, and what the Console holds matches
  QString console = batches.join(QString());
  QObject::disconnect(runner, nullptr, nullptr, nullptr);
  QObject::connect(runner, &ShellRunner::outputAppended, [&](const QString &text) { console += text; });
  QObject::connect(runner, &ShellRunner::outputTrimmed, [&](int count) { console.remove(0, count); trimmed += count; });
  const QString block = QString(99, QLatin1Char('x')) + QLatin1Char('\n');
  for (int round = 0; round < 6; ++round) {
    for (int i = 0; i < 1000; ++i)
      runner->appendLog(block);
    ASSERT_TRUE(waitFor([&] { return console.size() == runner->output().size(); }));
  }
  EXPECT_GT(trimmed, 0);
  EXPECT_LE(runner->output().size(), ShellRunner::kKeptChars);
  EXPECT_EQ(console, runner->output());
  EXPECT_TRUE(runner->output().startsWith(block));
}

// ---------------------------------------------------------------------------
// The Console's lines: pieces that end inside a line finish it later, and only the
// last kMaxLines are kept, dropped kDropLines at a time
// ---------------------------------------------------------------------------
#include "ConsoleLines.h"

TEST(ConsoleLinesTest, PiecesBecomeLinesAndTheOldestGo) {
  ConsoleLines lines;
  lines.append("Time = 0.1\nCourant Number mean: 0.0");
  ASSERT_EQ(lines.rowCount(), 2);
  lines.append("1 max: 0.2\nTime = 0.2\n");
  ASSERT_EQ(lines.rowCount(), 3);
  EXPECT_EQ(lines.data(lines.index(1), ConsoleLines::TextRole).toString(), "Courant Number mean: 0.01 max: 0.2");
  EXPECT_EQ(lines.data(lines.index(2), ConsoleLines::TextRole).toString(), "Time = 0.2");
  lines.append("\n");
  EXPECT_EQ(lines.rowCount(), 4);
  EXPECT_EQ(lines.text(), "Time = 0.1\nCourant Number mean: 0.01 max: 0.2\nTime = 0.2\n\n");

  for (int i = 0; i < ConsoleLines::kMaxLines + ConsoleLines::kDropLines; ++i)
    lines.append(QStringLiteral("line %1\n").arg(i));
  EXPECT_GE(lines.rowCount(), ConsoleLines::kMaxLines);
  EXPECT_LE(lines.rowCount(), ConsoleLines::kMaxLines + ConsoleLines::kDropLines);
  EXPECT_EQ(lines.data(lines.index(lines.rowCount() - 1), ConsoleLines::TextRole).toString(),
            QStringLiteral("line %1").arg(ConsoleLines::kMaxLines + ConsoleLines::kDropLines - 1));
  lines.clear();
  EXPECT_EQ(lines.rowCount(), 0);
  EXPECT_TRUE(lines.text().isEmpty());
}
