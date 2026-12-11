#include "cfdengine/PlotPath.h"

#include <gtest/gtest.h>

#include <cmath>

// A few points are drawn as they are
TEST(PlotPathTest, PointsInColumnsOfTheirOwnAreKept) {
  PlotPath path;
  const QVector<QPointF> points = {{0.5, 1}, {1.5, 3}, {2.5, 2}, {7.2, 5}};
  for (const QPointF &point : points)
    path.add(point);
  EXPECT_EQ(path.points(), points);
}

// A million values over 500 pixels: at most four a column, in order, each column's
// lowest and highest kept, and the curve's ends
TEST(PlotPathTest, AColumnKeepsItsFirstLowestHighestAndLast) {
  PlotPath path;
  const int count = 1000000;
  const double width = 500;
  QVector<double> low(int(width), 1e300), high(int(width), -1e300);
  QVector<QPointF> all;
  for (int i = 0; i < count; ++i) {
    const double x = width * i / count;
    const double y = std::sin(i * 0.001) + 0.3 * std::sin(i * 0.37);
    path.add({x, y});
    low[int(x)] = std::min(low[int(x)], y);
    high[int(x)] = std::max(high[int(x)], y);
    if (i == 0 || i == count - 1)
      all << QPointF(x, y);
  }
  const QVector<QPointF> kept = path.points();
  EXPECT_LE(kept.size(), 4 * int(width));
  EXPECT_GE(kept.size(), 2 * int(width));
  EXPECT_EQ(kept.first(), all.first());
  EXPECT_EQ(kept.last(), all.last());
  QVector<double> keptLow(int(width), 1e300), keptHigh(int(width), -1e300);
  for (int i = 0; i < kept.size(); ++i) {
    if (i > 0)
      EXPECT_GE(kept[i].x(), kept[i - 1].x());
    const int column = int(kept[i].x());
    keptLow[column] = std::min(keptLow[column], kept[i].y());
    keptHigh[column] = std::max(keptHigh[column], kept[i].y());
  }
  EXPECT_EQ(keptLow, low);
  EXPECT_EQ(keptHigh, high);
}
