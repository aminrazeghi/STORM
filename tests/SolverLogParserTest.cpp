#include "cfdengine/SolverLogParser.h"

#include <QFile>

#include <gtest/gtest.h>

namespace {

QString log(const QString &name) {
  QFile file(QStringLiteral(STORM_TEST_LOGS_DIR "/") + name);
  return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

} // namespace

// Real logs of a few iterations of pitzDaily, from v2606 and Foundation 12
TEST(SolverLogParserTest, ReadsEachStepsInitialResidualsFromEitherFork) {
  for (const char *name : {"esi-simpleFoam.log", "f12-foamRun.log"}) {
    SolverLogParser parser;
    const QString text = log(name);
    ASSERT_FALSE(text.isEmpty()) << name;
    EXPECT_TRUE(parser.feed(text));
    EXPECT_EQ(parser.steps(), 4) << name;
    EXPECT_DOUBLE_EQ(parser.time(), 4);
    EXPECT_EQ(parser.fields(), (QStringList{"Ux", "Uy", "p", "epsilon", "k"})) << parser.fields().join(' ').toStdString();
    ASSERT_EQ(parser.series("Ux").size(), 4);
    EXPECT_DOUBLE_EQ(parser.series("Ux").first().y(), 1);
    EXPECT_DOUBLE_EQ(parser.series("Ux").first().x(), 1);
    EXPECT_TRUE(parser.ended()) << name;
    EXPECT_FALSE(parser.converged());
    EXPECT_TRUE(parser.fatal().isEmpty());
  }
}

TEST(SolverLogParserTest, TextArrivesInPiecesAndATransientRunHasItsCourantNumber) {
  SolverLogParser parser;
  const QString text = log("esi-pimpleFoam.log");
  ASSERT_FALSE(text.isEmpty());
  // In pieces of 37 characters, as a process hands its output over
  for (qsizetype i = 0; i < text.size(); i += 37)
    parser.feed(text.mid(i, 37));
  EXPECT_GT(parser.steps(), 1);
  EXPECT_GT(parser.courantMax(), 0);
  // PISO solves p twice a step: the first is its residual
  EXPECT_EQ(parser.series("p").size(), parser.steps());
  EXPECT_DOUBLE_EQ(parser.series("p").first().y(), 1);
}

TEST(SolverLogParserTest, ConvergenceAndFatalErrorsAreRead) {
  SolverLogParser parser;
  parser.feed("Time = 12\n\nsmoothSolver:  Solving for Ux, Initial residual = 9e-06, Final residual = 1e-07, No Iterations 2\n"
              "\nSIMPLE solution converged in 12 iterations\n\nEnd\n");
  EXPECT_TRUE(parser.converged());
  EXPECT_EQ(parser.latest().value("Ux"), 9e-06);

  SolverLogParser failing;
  failing.feed("Time = 1\n\n--> FOAM FATAL ERROR: (openfoam-2606)\nMaximum number of iterations exceeded\n\n    From something\n");
  EXPECT_EQ(failing.fatal(), QStringLiteral("Maximum number of iterations exceeded"));
}

TEST(SolverLogParserTest, AContinuedRunCountsTheStepsOfTheRunsBeforeIt) {
  // 500 steps already run, the p and Ux residuals of each
  QVector<QPointF> earlier;
  for (int step = 1; step <= 500; ++step)
    earlier.append(QPointF(step, 0.1));
  SolverLogParser parser;
  parser.setHistory({{"p", earlier}, {"Ux", earlier}}, {"Ux", "p"});
  EXPECT_DOUBLE_EQ(parser.time(), 500);
  parser.feed("Time = 501\n\nsmoothSolver:  Solving for Ux, Initial residual = 9e-06, Final residual = 1e-07, No Iterations 2\n"
              "Time = 502\n\nsmoothSolver:  Solving for Ux, Initial residual = 8e-06, Final residual = 1e-07, No Iterations 2\n"
              "\nSIMPLE solution converged in 502 iterations\n");
  EXPECT_TRUE(parser.converged());
  EXPECT_EQ(parser.steps(), 2);
  EXPECT_EQ(parser.totalSteps(), 502);
  EXPECT_EQ(parser.series("Ux").size(), 502);
}

// A conjugate heat transfer log (v2606 chtMultiRegionSimpleFoam, a fluid and a solid
// region): each region's equations apart, as <region>/<field>
TEST(SolverLogParserTest, AMultiRegionLogKeepsEachRegionsResiduals) {
  SolverLogParser parser;
  const QString text = log("esi-chtMultiRegionSimpleFoam.log");
  ASSERT_FALSE(text.isEmpty());
  parser.feed(text);
  EXPECT_GE(parser.steps(), 20);
  const QStringList fields = parser.fields();
  // No Ux: buoyantCavity's SIMPLE, which the fluid takes, has no momentum predictor
  for (const char *field : {"fluid/h", "fluid/p_rgh", "fluid/k", "fluid/omega", "heater/h"})
    EXPECT_TRUE(fields.contains(field)) << field << " in " << fields.join(' ').toStdString();
  EXPECT_FALSE(fields.contains("h"));
  // The solid's h once a step, not once per region solved before it
  EXPECT_EQ(parser.series("heater/h").size(), parser.series("fluid/h").size());
}
