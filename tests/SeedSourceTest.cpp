#include "cfdengine/SeedSource.h"

#include <QJsonArray>

#include <gtest/gtest.h>

#include <cmath>

namespace {

using Point = SeedSource::Point;

Point pointOf(const QJsonValue &value) {
  const QJsonArray array = value.toArray();
  return {array.at(0).toDouble(), array.at(1).toDouble(), array.at(2).toDouble()};
}

void expectNear(const Point &actual, const Point &expected) {
  for (int i = 0; i < 3; ++i)
    EXPECT_NEAR(actual[i], expected[i], 1e-12) << "component " << i;
}

double distance(const Point &a, const Point &b) {
  return std::sqrt(std::pow(a[0] - b[0], 2) + std::pow(a[1] - b[1], 2) + std::pow(a[2] - b[2], 2));
}

// The heat sink's channel: 0.2 m along x, 0.08 m across y, 0.03 m high
const std::array<double, 6> kChannel{0, 0.2, -0.04, 0.04, 0, 0.03};

} // namespace

TEST(SeedSourceTest, EachDefaultSourceIsInsideTheMeshAndWithoutProblems) {
  for (const QString &type : SeedSource::types()) {
    const QJsonObject source = SeedSource::defaultSource(type, kChannel);
    EXPECT_EQ(source.value(QStringLiteral("type")).toString(), type);
    EXPECT_TRUE(SeedSource::problems(source).isEmpty()) << type.toStdString();
    const std::vector<Point> points = SeedSource::points(source, 20);
    ASSERT_FALSE(points.empty()) << type.toStdString();
    for (const Point &p : points) {
      EXPECT_GT(p[0], kChannel[0]) << type.toStdString();
      EXPECT_LT(p[0], kChannel[1]) << type.toStdString();
      EXPECT_GT(p[1], kChannel[2]) << type.toStdString();
      EXPECT_LT(p[1], kChannel[3]) << type.toStdString();
      EXPECT_GT(p[2], kChannel[4]) << type.toStdString();
      EXPECT_LT(p[2], kChannel[5]) << type.toStdString();
    }
  }
}

TEST(SeedSourceTest, TheDefaultLineCrossesTheFlowThroughTheMiddleShortOfTheBounds) {
  const QJsonObject line = SeedSource::defaultSource(QStringLiteral("line"), kChannel);
  // Across the longest side (x) along the next longest (y), 5% short at each end
  expectNear(pointOf(line.value(QStringLiteral("p1"))), {0.1, -0.036, 0.015});
  expectNear(pointOf(line.value(QStringLiteral("p2"))), {0.1, 0.036, 0.015});
  // An unknown type is a line
  EXPECT_EQ(SeedSource::defaultSource(QStringLiteral("blob"), kChannel).value(QStringLiteral("type")).toString(), "line");
}

TEST(SeedSourceTest, ALineSpreadsItsSeedsFromEndToEnd) {
  const QJsonObject line{{"type", "line"}, {"p1", QJsonArray{0, 0, 0}}, {"p2", QJsonArray{1, 0, 0}}};
  const std::vector<Point> points = SeedSource::points(line, 5);
  ASSERT_EQ(points.size(), 5u);
  expectNear(points.front(), {0, 0, 0});
  expectNear(points[2], {0.5, 0, 0});
  expectNear(points.back(), {1, 0, 0});
  // One seed is the middle
  ASSERT_EQ(SeedSource::points(line, 1).size(), 1u);
  expectNear(SeedSource::points(line, 1).front(), {0.5, 0, 0});
}

TEST(SeedSourceTest, ASphereAndACylinderFillTheirVolumeTheSameWayEachTime) {
  const QJsonObject sphere{{"type", "sphere"}, {"centre", QJsonArray{1, 2, 3}}, {"radius", 0.5}};
  const std::vector<Point> inSphere = SeedSource::points(sphere, 200);
  ASSERT_EQ(inSphere.size(), 200u);
  int outer = 0;
  for (const Point &p : inSphere) {
    EXPECT_LE(distance(p, {1, 2, 3}), 0.5 + 1e-12);
    outer += distance(p, {1, 2, 3}) > 0.5 * std::cbrt(0.5) ? 1 : 0;
  }
  // Through the volume: about half the points in the outer half of the volume
  EXPECT_GT(outer, 80);
  EXPECT_LT(outer, 120);
  EXPECT_EQ(SeedSource::points(sphere, 200), inSphere);

  const QJsonObject cylinder{{"type", "cylinder"}, {"p1", QJsonArray{0, 0, 0}}, {"p2", QJsonArray{0, 0, 2}}, {"radius", 0.1}};
  const std::vector<Point> inCylinder = SeedSource::points(cylinder, 50);
  ASSERT_EQ(inCylinder.size(), 50u);
  double low = 2, high = 0;
  for (const Point &p : inCylinder) {
    EXPECT_LE(std::hypot(p[0], p[1]), 0.1 + 1e-12);
    EXPECT_GE(p[2], 0);
    EXPECT_LE(p[2], 2);
    low = std::min(low, p[2]);
    high = std::max(high, p[2]);
  }
  // Along the whole axis
  EXPECT_LT(low, 0.2);
  EXPECT_GT(high, 1.8);
}

TEST(SeedSourceTest, ARectangleIsAGridAcrossItsNormalInItsProportions) {
  const QJsonObject rectangle{
      {"type", "rectangle"}, {"centre", QJsonArray{0.05, 0, 0.015}}, {"normal", "x"}, {"width", 0.08}, {"height", 0.02}};
  const std::vector<Point> points = SeedSource::points(rectangle, 16);
  // 8 columns across y (0.08) and 2 rows up z (0.02)
  ASSERT_EQ(points.size(), 16u);
  for (const Point &p : points) {
    EXPECT_NEAR(p[0], 0.05, 1e-12);
    EXPECT_LT(std::abs(p[1]), 0.04);
    EXPECT_GT(p[2], 0.005);
    EXPECT_LT(p[2], 0.025);
  }
  expectNear(points.front(), {0.05, -0.035, 0.01});
  expectNear(points.back(), {0.05, 0.035, 0.02});
  // A thin one is a row of as many seeds as asked for, not more
  const QJsonObject thin{
      {"type", "rectangle"}, {"centre", QJsonArray{0, 0, 0}}, {"normal", "x"}, {"width", 0.072}, {"height", 0.001}};
  EXPECT_EQ(SeedSource::points(thin, 20).size(), 20u);
  // The view draws its corners around it
  const QVariantList corners = SeedSource::scene(rectangle, false).value(QStringLiteral("corners")).toList();
  ASSERT_EQ(corners.size(), 4);
  const auto corner = [&corners](int i) {
    const QVariantList c = corners[i].toList();
    return Point{c[0].toDouble(), c[1].toDouble(), c[2].toDouble()};
  };
  expectNear(corner(0), {0.05, -0.04, 0.005});
  expectNear(corner(2), {0.05, 0.04, 0.025});
}

TEST(SeedSourceTest, DraggingALinesArrowsMovesItOrOneEnd) {
  const QJsonObject line{{"type", "line"}, {"p1", QJsonArray{0, 0, 0}}, {"p2", QJsonArray{1, 0, 0}}};
  const QList<Selector::Handle> handles = SeedSource::handles(line);
  ASSERT_EQ(handles.size(), 9);
  expectNear(handles[0].origin, {0.5, 0, 0});
  expectNear(handles[4].origin, {0, 0, 0});
  expectNear(handles[4].direction, {0, 1, 0});
  expectNear(handles[8].origin, {1, 0, 0});
  expectNear(handles[8].direction, {0, 0, 1});

  // Moving the whole line along y, landing on the step
  QJsonObject moved = SeedSource::dragged(line, 1, 0.0123, 0.01);
  expectNear(pointOf(moved.value(QStringLiteral("p1"))), {0, 0.01, 0});
  expectNear(pointOf(moved.value(QStringLiteral("p2"))), {1, 0.01, 0});
  // p1 along y, p2 along z
  moved = SeedSource::dragged(line, 4, 0.2, 0.01);
  expectNear(pointOf(moved.value(QStringLiteral("p1"))), {0, 0.2, 0});
  expectNear(pointOf(moved.value(QStringLiteral("p2"))), {1, 0, 0});
  moved = SeedSource::dragged(line, 8, -0.3, 0.01);
  expectNear(pointOf(moved.value(QStringLiteral("p2"))), {1, 0, -0.3});
}

TEST(SeedSourceTest, DraggingARectangleMovesItOrResizesItAboutItsCentre) {
  const QJsonObject rectangle{
      {"type", "rectangle"}, {"centre", QJsonArray{0, 0, 0}}, {"normal", "z"}, {"width", 1.0}, {"height", 0.5}};
  const QList<Selector::Handle> handles = SeedSource::handles(rectangle);
  ASSERT_EQ(handles.size(), 5);
  expectNear(handles[3].origin, {0.5, 0, 0});
  expectNear(handles[4].origin, {0, 0.25, 0});
  QJsonObject next = SeedSource::dragged(rectangle, 3, 0.1, 0.01);
  EXPECT_NEAR(next.value(QStringLiteral("width")).toDouble(), 1.2, 1e-12);
  expectNear(pointOf(next.value(QStringLiteral("centre"))), {0, 0, 0});
  // Never to nothing
  next = SeedSource::dragged(rectangle, 4, -5, 0.01);
  EXPECT_NEAR(next.value(QStringLiteral("height")).toDouble(), 0.01, 1e-12);
  next = SeedSource::dragged(rectangle, 2, 0.333, 0.01);
  expectNear(pointOf(next.value(QStringLiteral("centre"))), {0, 0, 0.33});
}

TEST(SeedSourceTest, ASphereAndACylinderAreDraggedAsSelectorsAre) {
  const QJsonObject sphere{{"type", "sphere"}, {"centre", QJsonArray{0, 0, 0}}, {"radius", 0.1}};
  ASSERT_EQ(SeedSource::handles(sphere).size(), 4);
  EXPECT_NEAR(SeedSource::dragged(sphere, 3, 0.05, 0.01).value(QStringLiteral("radius")).toDouble(), 0.15, 1e-12);
  const QJsonObject cylinder{{"type", "cylinder"}, {"p1", QJsonArray{0, 0, 0}}, {"p2", QJsonArray{0, 0, 1}}, {"radius", 0.1}};
  ASSERT_EQ(SeedSource::handles(cylinder).size(), 6);
}

TEST(SeedSourceTest, ASourceWithAProblemHasNoPointsNoArrowsAndNothingToDraw) {
  const QJsonObject flat{{"type", "rectangle"}, {"centre", QJsonArray{0, 0, 0}}, {"normal", "z"}, {"width", 0}, {"height", 1}};
  EXPECT_FALSE(SeedSource::problems(flat).isEmpty());
  EXPECT_TRUE(SeedSource::points(flat, 10).empty());
  EXPECT_TRUE(SeedSource::handles(flat).isEmpty());
  EXPECT_TRUE(SeedSource::scene(flat, true).isEmpty());
  EXPECT_FALSE(SeedSource::problems(QJsonObject{{"type", "sphere"}, {"centre", QJsonArray{0, 0, 0}}, {"radius", 0}}).isEmpty());
  EXPECT_FALSE(SeedSource::problems(QJsonObject{{"type", "line"}, {"p1", QJsonArray{0, 0, 0}}}).isEmpty());
  EXPECT_FALSE(SeedSource::problems(QJsonObject{{"type", "cone"}}).isEmpty());
  // Hidden arrows: the shape without them
  const QJsonObject line{{"type", "line"}, {"p1", QJsonArray{0, 0, 0}}, {"p2", QJsonArray{1, 0, 0}}};
  EXPECT_TRUE(SeedSource::scene(line, false).value(QStringLiteral("handles")).toList().isEmpty());
  EXPECT_FALSE(SeedSource::scene(line, false).value(QStringLiteral("active")).toBool());
  EXPECT_EQ(SeedSource::scene(line, true).value(QStringLiteral("handles")).toList().size(), 9);
}
