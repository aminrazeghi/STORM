#include "SeedSource.h"

#include <QJsonArray>

#include <algorithm>
#include <cmath>

namespace {

using Point = SeedSource::Point;

QJsonArray json(const Point &p) { return {p[0], p[1], p[2]}; }
QVariantList variant(const Point &p) { return {p[0], p[1], p[2]}; }

bool readPoint(const QJsonValue &value, Point &p) {
  const QJsonArray array = value.toArray();
  if (array.size() != 3)
    return false;
  for (int i = 0; i < 3; ++i) {
    if (!array[i].isDouble())
      return false;
    p[i] = array[i].toDouble();
  }
  return true;
}
Point pointOf(const QJsonValue &value) {
  Point p{};
  readPoint(value, p);
  return p;
}

Point add(const Point &a, const Point &b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Point sub(const Point &a, const Point &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Point times(const Point &a, double k) { return {a[0] * k, a[1] * k, a[2] * k}; }
double dot(const Point &a, const Point &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Point cross(const Point &a, const Point &b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
Point unit(const Point &a) {
  const double length = std::sqrt(dot(a, a));
  return length > 0 ? times(a, 1 / length) : Point{1, 0, 0};
}
Point axis(int i) {
  Point p{};
  p[i] = 1;
  return p;
}

// The golden angle, and the fractional parts of multiples of irrational numbers, spread
// points evenly without random numbers
const double kGoldenAngle = M_PI * (3 - std::sqrt(5.0));
double fraction(double x) { return x - std::floor(x); }

// A rectangle's normal axis, and its two in-plane axes (width's, height's)
int normalAxis(const QJsonObject &source) {
  const QString normal = source.value(QStringLiteral("normal")).toString();
  return normal == QLatin1String("x") ? 0 : normal == QLatin1String("y") ? 1 : 2;
}
std::array<int, 2> planeAxes(int normal) {
  if (normal == 0)
    return {1, 2};
  if (normal == 1)
    return {0, 2};
  return {0, 1};
}

// A round number near a value: its first digits, on a step a hundredth of size
double rounded(double value, double size) {
  if (!(size > 0))
    return value;
  const double step = std::pow(10, std::floor(std::log10(size / 100)));
  return std::round(value / step) * step;
}

constexpr double kSmallest = 1e-6;

} // namespace

namespace SeedSource {

QStringList types() {
  return {QStringLiteral("line"), QStringLiteral("sphere"), QStringLiteral("cylinder"), QStringLiteral("rectangle")};
}

QJsonObject defaultSource(const QString &type, const std::array<double, 6> &bounds) {
  const Point low{bounds[0], bounds[2], bounds[4]};
  const Point high{bounds[1], bounds[3], bounds[5]};
  const Point extent = sub(high, low);
  const double diagonal = std::sqrt(dot(extent, extent));
  Point centre = times(add(low, high), 0.5);
  for (double &c : centre)
    c = rounded(c, diagonal);
  // The longest side (the flow's likely direction) and the next longest
  std::array<int, 3> order{0, 1, 2};
  std::sort(order.begin(), order.end(), [&extent](int a, int b) { return extent[a] > extent[b]; });
  const int longest = order[0];
  const int across = order[1];
  const auto size = [diagonal](double value) { return std::max(rounded(value, diagonal), kSmallest); };
  QJsonObject source{{QStringLiteral("type"), type}};
  // A shape near one end of the flow, 10% along its longest side, so its streamlines run the
  // length of the mesh (they are traced both ways), and sized to the section's smaller side
  const int third = order[2];
  Point nearEnd = centre;
  nearEnd[longest] = rounded(low[longest] + 0.1 * extent[longest], diagonal);
  const double section = std::min(extent[across], extent[third]);
  if (type == QLatin1String("sphere")) {
    source.insert(QStringLiteral("centre"), json(nearEnd));
    source.insert(QStringLiteral("radius"), size(0.3 * section));
  } else if (type == QLatin1String("cylinder")) {
    // Along the flow, short, as a jet's core would be
    Point p1 = nearEnd, p2 = nearEnd;
    p1[longest] -= size(0.05 * extent[longest]);
    p2[longest] += size(0.05 * extent[longest]);
    source.insert(QStringLiteral("p1"), json(p1));
    source.insert(QStringLiteral("p2"), json(p2));
    source.insert(QStringLiteral("radius"), size(0.3 * section));
  } else if (type == QLatin1String("rectangle")) {
    // Across the flow, 90% of the section
    static const char *kNames[] = {"x", "y", "z"};
    const std::array<int, 2> plane = planeAxes(longest);
    source.insert(QStringLiteral("centre"), json(nearEnd));
    source.insert(QStringLiteral("normal"), QString::fromLatin1(kNames[longest]));
    source.insert(QStringLiteral("width"), size(0.9 * extent[plane[0]]));
    source.insert(QStringLiteral("height"), size(0.9 * extent[plane[1]]));
  } else {
    // A line through the middle across the flow, 5% short of the bounds at each end: one
    // on the mesh's side has its seeds on the boundary or outside, and starts nothing
    Point p1 = centre, p2 = centre;
    p1[across] = rounded(low[across] + 0.05 * extent[across], diagonal);
    p2[across] = rounded(high[across] - 0.05 * extent[across], diagonal);
    source.insert(QStringLiteral("type"), QStringLiteral("line"));
    source.insert(QStringLiteral("p1"), json(p1));
    source.insert(QStringLiteral("p2"), json(p2));
  }
  return source;
}

QStringList problems(const QJsonObject &source) {
  const QString type = source.value(QStringLiteral("type")).toString();
  Point p{};
  if (type == QLatin1String("line")) {
    if (!readPoint(source.value(QStringLiteral("p1")), p) || !readPoint(source.value(QStringLiteral("p2")), p))
      return {QStringLiteral("A line needs its two ends.")};
    return {};
  }
  if (type == QLatin1String("sphere") || type == QLatin1String("cylinder")) {
    const QString pointKey = type == QLatin1String("sphere") ? QStringLiteral("centre") : QStringLiteral("p1");
    if (!readPoint(source.value(pointKey), p) ||
        (type == QLatin1String("cylinder") && !readPoint(source.value(QStringLiteral("p2")), p)))
      return {QStringLiteral("The %1 needs its points.").arg(type)};
    return Selector::problems(source);
  }
  if (type == QLatin1String("rectangle")) {
    if (!readPoint(source.value(QStringLiteral("centre")), p))
      return {QStringLiteral("A rectangle needs its centre.")};
    if (!(source.value(QStringLiteral("width")).toDouble() > 0) || !(source.value(QStringLiteral("height")).toDouble() > 0))
      return {QStringLiteral("A rectangle needs a width and a height above 0.")};
    const QString normal = source.value(QStringLiteral("normal")).toString();
    if (normal != QLatin1String("x") && normal != QLatin1String("y") && normal != QLatin1String("z"))
      return {QStringLiteral("A rectangle's normal is x, y, or z.")};
    return {};
  }
  return {QStringLiteral("Unknown seed source %1.").arg(type)};
}

std::vector<Point> points(const QJsonObject &source, int count) {
  std::vector<Point> list;
  if (count < 1 || !problems(source).isEmpty())
    return list;
  const QString type = source.value(QStringLiteral("type")).toString();
  if (type == QLatin1String("line")) {
    const Point p1 = pointOf(source.value(QStringLiteral("p1")));
    const Point p2 = pointOf(source.value(QStringLiteral("p2")));
    if (count == 1)
      return {times(add(p1, p2), 0.5)};
    for (int i = 0; i < count; ++i)
      list.push_back(add(p1, times(sub(p2, p1), double(i) / (count - 1))));
  } else if (type == QLatin1String("sphere")) {
    // A Fibonacci sphere's directions, at radii spreading the points evenly through the volume
    const Point centre = pointOf(source.value(QStringLiteral("centre")));
    const double radius = source.value(QStringLiteral("radius")).toDouble();
    for (int i = 0; i < count; ++i) {
      const double z = 1 - 2 * (i + 0.5) / count;
      const double ring = std::sqrt(std::max(0.0, 1 - z * z));
      const double angle = i * kGoldenAngle;
      const double r = radius * std::cbrt(fraction((i + 0.5) * 0.6180339887498949));
      list.push_back(add(centre, times(Point{ring * std::cos(angle), ring * std::sin(angle), z}, r)));
    }
  } else if (type == QLatin1String("cylinder")) {
    // A sunflower across the axis, each point at its own place along it
    const Point p1 = pointOf(source.value(QStringLiteral("p1")));
    const Point p2 = pointOf(source.value(QStringLiteral("p2")));
    const double radius = source.value(QStringLiteral("radius")).toDouble();
    const Point along = unit(sub(p2, p1));
    int least = 0;
    for (int i = 1; i < 3; ++i)
      least = std::abs(along[i]) < std::abs(along[least]) ? i : least;
    const Point u = unit(cross(along, axis(least)));
    const Point v = cross(along, u);
    for (int i = 0; i < count; ++i) {
      const double r = radius * std::sqrt((i + 0.5) / count);
      const double angle = i * kGoldenAngle;
      const double t = count == 1 ? 0.5 : fraction((i + 0.5) * 0.7548776662466927);
      const Point onAxis = add(p1, times(sub(p2, p1), t));
      list.push_back(add(onAxis, add(times(u, r * std::cos(angle)), times(v, r * std::sin(angle)))));
    }
  } else if (type == QLatin1String("rectangle")) {
    const Point centre = pointOf(source.value(QStringLiteral("centre")));
    const std::array<int, 2> plane = planeAxes(normalAxis(source));
    const double width = source.value(QStringLiteral("width")).toDouble();
    const double height = source.value(QStringLiteral("height")).toDouble();
    // Columns and rows in the rectangle's proportions, cells as square as they come
    // (never more columns than seeds, as a thin rectangle would ask for)
    const int columns = std::clamp(int(std::lround(std::sqrt(count * width / height))), 1, count);
    const int rows = std::max(1, int(std::lround(double(count) / columns)));
    for (int row = 0; row < rows; ++row) {
      for (int column = 0; column < columns; ++column) {
        Point p = centre;
        p[plane[0]] += width * ((column + 0.5) / columns - 0.5);
        p[plane[1]] += height * ((row + 0.5) / rows - 0.5);
        list.push_back(p);
      }
    }
  }
  return list;
}

QList<Selector::Handle> handles(const QJsonObject &source) {
  const QString type = source.value(QStringLiteral("type")).toString();
  if (!problems(source).isEmpty())
    return {};
  if (type == QLatin1String("sphere") || type == QLatin1String("cylinder"))
    return Selector::handles(source);
  QList<Selector::Handle> list;
  const auto along = [&list](const Point &at, const QString &role) {
    for (int i = 0; i < 3; ++i)
      list.append({at, axis(i), role});
  };
  if (type == QLatin1String("line")) {
    const Point p1 = pointOf(source.value(QStringLiteral("p1")));
    const Point p2 = pointOf(source.value(QStringLiteral("p2")));
    along(times(add(p1, p2), 0.5), QStringLiteral("move"));
    along(p1, QStringLiteral("point"));
    along(p2, QStringLiteral("point"));
  } else if (type == QLatin1String("rectangle")) {
    const Point centre = pointOf(source.value(QStringLiteral("centre")));
    const std::array<int, 2> plane = planeAxes(normalAxis(source));
    along(centre, QStringLiteral("move"));
    list.append({add(centre, times(axis(plane[0]), 0.5 * source.value(QStringLiteral("width")).toDouble())), axis(plane[0]),
                 QStringLiteral("resize")});
    list.append({add(centre, times(axis(plane[1]), 0.5 * source.value(QStringLiteral("height")).toDouble())), axis(plane[1]),
                 QStringLiteral("resize")});
  }
  return list;
}

QJsonObject dragged(const QJsonObject &source, int handle, double distance, double step) {
  const QString type = source.value(QStringLiteral("type")).toString();
  if (type == QLatin1String("sphere") || type == QLatin1String("cylinder"))
    return Selector::dragged(source, handle, distance, {}, 0, step);
  // As Selector's: divided rather than multiplied by a fine step, so 0.15 stays 0.15
  const auto snap = [step](double value) {
    if (!(step > 0))
      return value;
    return step < 1 ? std::round(value / step) / std::round(1 / step) : std::round(value / step) * step;
  };
  const auto size = [&snap, step](double value) { return std::max(snap(value), step > 0 ? step : kSmallest); };
  QJsonObject next = source;
  if (type == QLatin1String("line")) {
    Point p1 = pointOf(source.value(QStringLiteral("p1")));
    Point p2 = pointOf(source.value(QStringLiteral("p2")));
    if (handle >= 0 && handle < 3) {
      // p1 lands on the step, and p2 moves as far
      const double moved = snap(p1[handle] + distance) - p1[handle];
      p1[handle] += moved;
      p2[handle] += moved;
    } else if (handle >= 3 && handle < 6) {
      p1[handle - 3] = snap(p1[handle - 3] + distance);
    } else if (handle >= 6 && handle < 9) {
      p2[handle - 6] = snap(p2[handle - 6] + distance);
    }
    next.insert(QStringLiteral("p1"), json(p1));
    next.insert(QStringLiteral("p2"), json(p2));
  } else if (type == QLatin1String("rectangle")) {
    Point centre = pointOf(source.value(QStringLiteral("centre")));
    if (handle >= 0 && handle < 3) {
      centre[handle] = snap(centre[handle] + distance);
      next.insert(QStringLiteral("centre"), json(centre));
    } else if (handle == 3 || handle == 4) {
      // Its edge follows the arrow, the opposite edge as far the other way
      const QString key = handle == 3 ? QStringLiteral("width") : QStringLiteral("height");
      next.insert(key, size(source.value(key).toDouble() + 2 * distance));
    }
  }
  return next;
}

QVariantMap scene(const QJsonObject &source, bool withHandles) {
  if (!problems(source).isEmpty())
    return {};
  QVariantMap drawn = source.toVariantMap();
  if (source.value(QStringLiteral("type")).toString() == QLatin1String("rectangle")) {
    // Its corners, in order around it
    const Point centre = pointOf(source.value(QStringLiteral("centre")));
    const std::array<int, 2> plane = planeAxes(normalAxis(source));
    const double w = 0.5 * source.value(QStringLiteral("width")).toDouble();
    const double h = 0.5 * source.value(QStringLiteral("height")).toDouble();
    QVariantList corners;
    for (const auto &[a, b] : {std::pair{-1, -1}, std::pair{1, -1}, std::pair{1, 1}, std::pair{-1, 1}}) {
      Point corner = centre;
      corner[plane[0]] += a * w;
      corner[plane[1]] += b * h;
      corners.append(QVariant(variant(corner)));
    }
    drawn.insert(QStringLiteral("corners"), corners);
  }
  QVariantList arrows;
  if (withHandles) {
    for (const Selector::Handle &handle : handles(source))
      arrows.append(QVariantMap{{QStringLiteral("origin"), variant(handle.origin)},
                                {QStringLiteral("direction"), variant(handle.direction)},
                                {QStringLiteral("role"), handle.role}});
  }
  drawn.insert(QStringLiteral("handles"), arrows);
  drawn.insert(QStringLiteral("active"), withHandles);
  return drawn;
}

} // namespace SeedSource
