#include "cfdengine/ResidualHistory.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace {

// The first rows of what v2606's solverInfo wrote for pitzDaily, tabs and padding as written
const char *kEsi =
    "# Solver information\n"
    "# Time        \tU_solver      \tUx_initial    \tUx_final      \tUx_iters      \tUy_initial    \tUy_final      \tUy_iters      "
    "\tU_converged   \tp_solver      \tp_initial     \tp_final       \tp_iters       \tp_converged   \n"
    "1             \tsmoothSolver\t1.000000e+00\t5.381010e-02\t1\t1.000000e+00\t3.092500e-02\t2\tfalse\tGAMG\t1.000000e+00\t6.842700e-02\t17\ttrue\n"
    "2             \tsmoothSolver\t4.378240e-01\t3.082410e-02\t5\t2.835310e-01\t2.585250e-02\t4\tfalse\tGAMG\t5.224200e-02\t4.241730e-03\t15\ttrue\n";

// What Foundation 12's residuals wrote for pitzDaily, with the start time's row of N/A
const char *kFoundation =
    "# Residuals   \n"
    "# Time        \tUx            \tUy            \tp             \tk             \tepsilon       \n"
    "0             \tN/A\tN/A\tN/A\tN/A\n"
    "0.000111111   \t1.000000e+00\t1.000000e+00\t1.000000e+00\t1.000000e+00\t7.758705e-02\n";

void write(const QString &path, const QByteArray &text) {
  QDir().mkpath(QFileInfo(path).path());
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write(text);
}

} // namespace

TEST(ResidualHistoryTest, ReadsEsisInitialResidualsByComponent) {
  const ResidualHistory::Series series = ResidualHistory::parse(kEsi);
  EXPECT_EQ(series.order, (QStringList{"Ux", "Uy", "p"}));
  ASSERT_EQ(series.points.value("p").size(), 2);
  EXPECT_EQ(series.points.value("Uy").at(1), QPointF(2, 0.283531));
  EXPECT_EQ(series.points.value("p").at(1), QPointF(2, 0.052242));
}

TEST(ResidualHistoryTest, ReadsFoundationsColumnsAndSkipsNotAvailable) {
  const ResidualHistory::Series series = ResidualHistory::parse(kFoundation);
  EXPECT_EQ(series.order, (QStringList{"Ux", "Uy", "p", "k", "epsilon"}));
  ASSERT_EQ(series.points.value("epsilon").size(), 1);
  EXPECT_EQ(series.points.value("epsilon").first(), QPointF(0.000111111, 0.07758705));
}

TEST(ResidualHistoryTest, AContinuedRunReplacesWhatTheEarlierOneWroteAfterItsStart) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  // The first run went to 3 and wrote its last time at 2; the second went on from 2
  write(dir.filePath("postProcessing/residuals/0/solverInfo.dat"),
        "# Time\tp_solver\tp_initial\n1\tGAMG\t0.5\n2\tGAMG\t0.4\n3\tGAMG\t0.3\n");
  write(dir.filePath("postProcessing/residuals/2/solverInfo.dat"),
        "# Time\tp_solver\tp_initial\n3\tGAMG\t0.25\n4\tGAMG\t0.2\n");
  const ResidualHistory::Series all = ResidualHistory::read(dir.path());
  EXPECT_EQ(all.points.value("p"), (QVector<QPointF>{{1, 0.5}, {2, 0.4}, {3, 0.25}, {4, 0.2}}));
  // Up to the time a run goes on from
  EXPECT_EQ(ResidualHistory::read(dir.path(), 3).points.value("p"), (QVector<QPointF>{{1, 0.5}, {2, 0.4}, {3, 0.25}}));
  EXPECT_TRUE(ResidualHistory::read(dir.filePath("nothing")).points.isEmpty());
}

// A multi-region case's residuals, a function object per region, named as the log names
// them: <region>/<field>
TEST(ResidualHistoryTest, EachRegionsResidualsAreNamedAfterIt) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  write(dir.filePath("postProcessing/Fluid/residuals_Fluid/0/solverInfo.dat"),
        "# Time\th_solver\th_initial\tp_rgh_solver\tp_rgh_initial\n1\tPBiCGStab\t0.5\tGAMG\t0.6\n2\tPBiCGStab\t0.1\tGAMG\t0.2\n");
  write(dir.filePath("postProcessing/Copper/residuals_Copper/0/solverInfo.dat"),
        "# Time\th_solver\th_initial\n1\tGAMG\t0.9\n2\tGAMG\t0.3\n");
  // A monitor's directory is not a region's residuals
  write(dir.filePath("postProcessing/Fluid/cpuT/0/surfaceFieldValue.dat"), "# Time\tareaAverage(T)\n1\t300\n");
  const ResidualHistory::Series series = ResidualHistory::read(dir.path());
  EXPECT_EQ(series.order, (QStringList{"Copper/h", "Fluid/h", "Fluid/p_rgh"}));
  EXPECT_EQ(series.points.value("Fluid/p_rgh"), (QVector<QPointF>{{1, 0.6}, {2, 0.2}}));
  EXPECT_EQ(series.points.value("Copper/h").last(), QPointF(2, 0.3));
}
