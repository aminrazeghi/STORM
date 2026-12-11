#include "SolverCases.h"

#include "cfdengine/InitializationSurfaces.h"
#include "cfdengine/StlFile.h"
#include "cfdengine/solvers/Selector.h"

#include <QDir>
#include <QJsonArray>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include <cmath>

namespace {

Selector::Point pointOf(const QJsonValue &value) {
  const QJsonArray array = value.toArray();
  return {array.at(0).toDouble(), array.at(1).toDouble(), array.at(2).toDouble()};
}

void expectNear(const Selector::Point &actual, const Selector::Point &expected) {
  for (int i = 0; i < 3; ++i)
    EXPECT_NEAR(actual[i], expected[i], 1e-12) << "component " << i;
}

double length(const Selector::Point &p) { return std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]); }

} // namespace

TEST(SelectorTest, ABoxHasAnArrowOnEachSideAndThreeThatMoveIt) {
  const QJsonObject box = Selector::box({0, 0, 0}, {2, 1, 1});
  const QList<Selector::Handle> handles = Selector::handles(box);
  ASSERT_EQ(handles.size(), 9);
  // x max: the middle of its side, pointing out
  expectNear(handles[1].origin, {2, 0.5, 0.5});
  expectNear(handles[1].direction, {1, 0, 0});
  EXPECT_EQ(handles[1].role, "resize");
  expectNear(handles[2].origin, {1, 0, 0.5});
  expectNear(handles[2].direction, {0, -1, 0});
  EXPECT_EQ(handles[7].role, "move");
  expectNear(handles[7].direction, {0, 1, 0});

  // Pulling x max out grows it; pulling y min out lowers the min
  expectNear(pointOf(Selector::dragged(box, 1, 0.5).value("max")), {2.5, 1, 1});
  expectNear(pointOf(Selector::dragged(box, 2, 0.25).value("min")), {0, -0.25, 0});
  // A side stops short of the other
  const QJsonObject squashed = Selector::dragged(box, 1, -5);
  EXPECT_GT(pointOf(squashed.value("max"))[0], 0);
  EXPECT_TRUE(Selector::problems(squashed).isEmpty());
  // Moving along z keeps its size
  const QJsonObject moved = Selector::dragged(box, 8, -0.5);
  expectNear(pointOf(moved.value("min")), {0, 0, -0.5});
  expectNear(pointOf(moved.value("max")), {2, 1, 0.5});
}

TEST(SelectorTest, ASphereMovesAndChangesItsRadius) {
  const QJsonObject sphere{{"type", "sphere"}, {"centre", QJsonArray{1, 2, 3}}, {"radius", 0.5}};
  const QList<Selector::Handle> handles = Selector::handles(sphere);
  ASSERT_EQ(handles.size(), 4);
  // The radius's arrow on the surface, apart from the moving ones
  EXPECT_NEAR(length({handles[3].origin[0] - 1, handles[3].origin[1] - 2, handles[3].origin[2] - 3}), 0.5, 1e-12);
  EXPECT_EQ(handles[3].role, "resize");
  EXPECT_DOUBLE_EQ(Selector::dragged(sphere, 3, 0.25).value("radius").toDouble(), 0.75);
  EXPECT_GT(Selector::dragged(sphere, 3, -2).value("radius").toDouble(), 0);
  expectNear(pointOf(Selector::dragged(sphere, 1, 1).value("centre")), {1, 3, 3});
}

TEST(SelectorTest, ACylinderMovesStretchesAtEitherEndAndWidens) {
  const QJsonObject cylinder{{"type", "cylinder"}, {"p1", QJsonArray{0, 0, 0}}, {"p2", QJsonArray{0, 0, 2}}, {"radius", 0.1}};
  const QList<Selector::Handle> handles = Selector::handles(cylinder);
  ASSERT_EQ(handles.size(), 6);
  expectNear(handles[3].direction, {0, 0, -1});
  expectNear(handles[4].origin, {0, 0, 2});
  // The radius's arrow is across the axis, and not along x or y, where the moving ones are
  EXPECT_NEAR(handles[5].direction[2], 0, 1e-12);
  EXPECT_GT(std::abs(handles[5].direction[0]), 0.1);
  EXPECT_GT(std::abs(handles[5].direction[1]), 0.1);

  expectNear(pointOf(Selector::dragged(cylinder, 3, 0.5).value("p1")), {0, 0, -0.5});
  expectNear(pointOf(Selector::dragged(cylinder, 4, 0.5).value("p2")), {0, 0, 2.5});
  // An end stops short of the other, so the axis keeps its direction
  const QJsonObject shortest = Selector::dragged(cylinder, 4, -10);
  EXPECT_GT(pointOf(shortest.value("p2"))[2], 0);
  EXPECT_TRUE(Selector::problems(shortest).isEmpty());
  EXPECT_DOUBLE_EQ(Selector::dragged(cylinder, 5, 0.1).value("radius").toDouble(), 0.2);
  const QJsonObject moved = Selector::dragged(cylinder, 0, 1);
  expectNear(pointOf(moved.value("p1")), {1, 0, 0});
  expectNear(pointOf(moved.value("p2")), {1, 0, 2});
}

TEST(SelectorTest, ASurfaceMovesScalesAndMovesItsOutsidePoint) {
  const QJsonObject surface{{"type", "surface"}, {"geometry", "tank"}, {"side", "inside"}, {"outsidePoint", QJsonArray{5, 5, 5}}};
  const Selector::Point centre{1, 1, 1};
  const double half = 2;
  const QList<Selector::Handle> handles = Selector::handles(surface, centre, half);
  ASSERT_EQ(handles.size(), 7);
  expectNear(handles[0].origin, centre);
  expectNear(handles[4].origin, {5, 5, 5});
  EXPECT_EQ(handles[4].role, "point");
  EXPECT_FALSE(Selector::surfaceMoved(surface));
  EXPECT_EQ(Selector::surfaceCopyName(surface), "tank");

  const QJsonObject moved = Selector::dragged(surface, 2, 0.5, centre, half);
  expectNear(Selector::surfaceTranslate(moved), {0, 0, 0.5});
  EXPECT_TRUE(Selector::surfaceMoved(moved));
  // Its copy has a name of its own, by where it is
  EXPECT_TRUE(Selector::surfaceCopyName(moved).startsWith("tank_moved_"));
  EXPECT_NE(Selector::surfaceCopyName(moved), Selector::surfaceCopyName(Selector::dragged(surface, 2, 0.25, centre, half)));
  // The scale's arrow moves by half the diagonal per unit of scale
  EXPECT_DOUBLE_EQ(Selector::surfaceScale(Selector::dragged(surface, 3, 1, centre, half)), 1.5);
  // Back where it was, it has neither key
  const QJsonObject back = Selector::dragged(moved, 2, -0.5, centre, half);
  EXPECT_FALSE(back.contains("translate"));
  EXPECT_EQ(Selector::surfaceCopyName(back), "tank");
  expectNear(pointOf(Selector::dragged(surface, 5, -1, centre, half).value("outsidePoint")), {5, 4, 5});

  QJsonObject flat = surface;
  flat.insert("scale", 0);
  EXPECT_TRUE(Selector::problems(flat).join(" ").contains("scale must be above 0"));
}

TEST(SelectorTest, AMovedStlIsCopiedMovedAndCheckedWhereItIs) {
  QTemporaryDir project;
  QDir(project.path()).mkpath("geometry");
  const QString file = project.filePath("geometry/tank.stl");
  ASSERT_TRUE(cases::writeBoxStl(file, {0, 0, 0}, {1, 1, 1}));
  std::array<double, 3> centre{};
  double half = 0;
  ASSERT_TRUE(InitializationSurfaces::frame(file, centre, half));
  expectNear(centre, {0.5, 0.5, 0.5});
  EXPECT_NEAR(half, std::sqrt(3.0) / 2, 1e-12);

  // Twice as large about its middle, then 2 along x: from (1.5 -0.5 -0.5) to (3.5 1.5 1.5)
  const QByteArray placed = placedStl(file, centre, 2, {2, 0, 0}, "tank");
  QTemporaryDir out;
  const QString copy = out.filePath("placed.stl");
  QFile write(copy);
  ASSERT_TRUE(write.open(QIODevice::WriteOnly));
  write.write(placed);
  write.close();
  std::array<double, 3> low{}, high{};
  ASSERT_TRUE(stlBounds(copy, low, high));
  expectNear(low, {1.5, -0.5, -0.5});
  expectNear(high, {3.5, 1.5, 1.5});
  EXPECT_TRUE(stlClosure(copy).closed());
  EXPECT_TRUE(stlContains(copy, {3, 1, 1}));
  EXPECT_FALSE(stlContains(copy, {0.5, 0.5, 0.5}));
}

TEST(SelectorTest, ADragLandsOnTheStep) {
  const QJsonObject box = Selector::box({0.0123, 0, 0}, {1, 1, 1});
  const double step = 0.001;
  // A side lands on the step
  EXPECT_EQ(pointOf(Selector::dragged(box, 1, 0.14987, {}, 0, step).value("max"))[0], 1.15);
  // Moving puts the min on the step and keeps the size
  const QJsonObject moved = Selector::dragged(box, 6, 0.1, {}, 0, step);
  EXPECT_EQ(pointOf(moved.value("min"))[0], 0.112);
  EXPECT_NEAR(pointOf(moved.value("max"))[0] - pointOf(moved.value("min"))[0], 1 - 0.0123, 1e-12);
  const QJsonObject sphere{{"type", "sphere"}, {"centre", QJsonArray{0, 0, 0}}, {"radius", 0.1}};
  EXPECT_EQ(Selector::dragged(sphere, 3, 0.05149, {}, 0, step).value("radius").toDouble(), 0.151);
  EXPECT_EQ(Selector::dragged(sphere, 3, -1, {}, 0, step).value("radius").toDouble(), step);
  const QJsonObject surface{{"type", "surface"}, {"geometry", "tank"}, {"side", "inside"}, {"outsidePoint", QJsonArray{5, 5, 5}}};
  EXPECT_EQ(Selector::surfaceScale(Selector::dragged(surface, 3, 0.5234, {}, 1, step)), 1.52);
}

// Everything below a plane: one arrow along its normal, which raises or lowers it onto
// the step; written as a rotated box whose top face is the plane
TEST(SelectorTest, ALevelRisesAlongItsNormalAndIsARotatedBoxBelowIt) {
  const double s = std::sin(10 * M_PI / 180), c = std::cos(10 * M_PI / 180);
  const QJsonObject level{{"type", "level"}, {"point", QJsonArray{0.5, 0, 0.25}}, {"normal", QJsonArray{s, 0, c}}};
  EXPECT_TRUE(Selector::problems(level).isEmpty());
  EXPECT_FALSE(Selector::problems(QJsonObject{{"type", "level"}, {"point", QJsonArray{0, 0, 0}}, {"normal", QJsonArray{0, 0, 0}}}).isEmpty());
  const QList<Selector::Handle> handles = Selector::handles(level);
  ASSERT_EQ(handles.size(), 1);
  expectNear(handles[0].origin, {0.5, 0, 0.25});
  expectNear(handles[0].direction, {s, 0, c});
  // Raised 0.1 along its normal, its height along the normal on the step
  const QJsonObject raised = Selector::dragged(level, 0, 0.1, {}, 0, 0.01);
  const Selector::Point p = pointOf(raised.value("point"));
  const double height = p[0] * s + p[2] * c;
  EXPECT_NEAR(height, std::round((0.5 * s + 0.25 * c + 0.1) / 0.01) * 0.01, 1e-12);
  // The point moved along the normal only
  EXPECT_NEAR(p[1], 0, 1e-12);
  EXPECT_NEAR((p[0] - 0.5) * c - (p[2] - 0.25) * s, 0, 1e-12);

  const auto adapter = cases::esi();
  DictNode coeffs;
  QString error;
  ASSERT_EQ(Selector::writeCellSource(level, *adapter, coeffs, &error), QStringLiteral("rotatedBoxToCell")) << error.toStdString();
  // The box's corner plus its k edge is on the plane, below it everywhere else: a point of
  // the box's top face is the plane's
  const auto read = [&](const char *key) {
    const QStringList numbers = coeffs.value(QLatin1String(key)).remove('(').remove(')').split(' ', Qt::SkipEmptyParts);
    return Selector::Point{numbers.value(0).toDouble(), numbers.value(1).toDouble(), numbers.value(2).toDouble()};
  };
  const Selector::Point origin = read("origin"), i = read("i"), j = read("j"), k = read("k");
  const Selector::Point top{origin[0] + k[0] + 0.5 * (i[0] + j[0]), origin[1] + k[1] + 0.5 * (i[1] + j[1]),
                            origin[2] + k[2] + 0.5 * (i[2] + j[2])};
  // On the plane through (0.5 0 0.25) with the normal, to the digits written
  EXPECT_NEAR((top[0] - 0.5) * s + (top[2] - 0.25) * c, 0, 1e-6);
  // k points up along the normal, i x j along k: a right-handed box
  EXPECT_GT(k[0] * s + k[2] * c, 0);
  const Selector::Point ixj{i[1] * j[2] - i[2] * j[1], i[2] * j[0] - i[0] * j[2], i[0] * j[1] - i[1] * j[0]};
  EXPECT_GT(ixj[0] * k[0] + ixj[1] * k[1] + ixj[2] * k[2], 0);
}
