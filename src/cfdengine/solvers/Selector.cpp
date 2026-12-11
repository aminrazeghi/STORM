#include "Selector.h"

#include "DictTemplate.h"
#include "ForkAdapter.h"
#include "ICaseLayout.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace {

QJsonArray point(const std::array<double, 3> &p) { return {p[0], p[1], p[2]}; }

bool readPoint(const QJsonValue &value, std::array<double, 3> &p) {
  const QJsonArray array = value.toArray();
  if (array.size() != 3)
    return false;
  for (int i = 0; i < 3; ++i)
    p[i] = array[i].toDouble();
  return true;
}

QString pointText(const QJsonValue &value) { return DictTemplate::foamValue(value); }

using Selector::Point;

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

// A direction across a cylinder's axis, between two perpendiculars, so its arrow is apart
// from the moving arrows along x, y, and z
Point across(const Point &axisDirection) {
  const Point a = unit(axisDirection);
  // The world axis least along the cylinder's
  int least = 0;
  for (int i = 1; i < 3; ++i) {
    if (std::abs(a[i]) < std::abs(a[least]))
      least = i;
  }
  const Point u = unit(cross(a, axis(least)));
  const Point v = cross(a, u);
  return unit(add(u, v));
}

const Point kDiagonal{1 / std::sqrt(3.0), 1 / std::sqrt(3.0), 1 / std::sqrt(3.0)};
// The smallest size a drag leaves, in metres
constexpr double kSmallest = 1e-6;
// Half the side of the box a level is written as, in metres: beyond any mesh
constexpr double kLevelReach = 1e4;

} // namespace

namespace Selector {

QJsonObject box(const std::array<double, 3> &min, const std::array<double, 3> &max) {
  return {{QStringLiteral("type"), QStringLiteral("box")}, {QStringLiteral("min"), point(min)}, {QStringLiteral("max"), point(max)}};
}

bool boxCorners(const QJsonObject &selector, std::array<double, 3> &min, std::array<double, 3> &max) {
  return selector.value(QStringLiteral("type")).toString() == QLatin1String("box") &&
         readPoint(selector.value(QStringLiteral("min")), min) && readPoint(selector.value(QStringLiteral("max")), max);
}

QString surfaceName(const QJsonObject &selector) {
  return selector.value(QStringLiteral("type")).toString() == QLatin1String("surface") ? selector.value(QStringLiteral("geometry")).toString()
                                                                                       : QString();
}

QStringList problems(const QJsonObject &selector) {
  QStringList found;
  const QString type = selector.value(QStringLiteral("type")).toString();
  std::array<double, 3> a{}, b{};
  if (type == QLatin1String("box") && boxCorners(selector, a, b)) {
    static const char *const kAxes[] = {"x", "y", "z"};
    for (int axis = 0; axis < 3; ++axis) {
      if (a[axis] >= b[axis])
        found << QStringLiteral("the box's min %1 (%2) must be below its max (%3).").arg(QLatin1String(kAxes[axis])).arg(a[axis]).arg(b[axis]);
    }
  }
  if ((type == QLatin1String("sphere") || type == QLatin1String("cylinder")) && selector.value(QStringLiteral("radius")).toDouble() <= 0)
    found << QStringLiteral("the radius must be above 0.");
  if (type == QLatin1String("cylinder") && readPoint(selector.value(QStringLiteral("p1")), a) &&
      readPoint(selector.value(QStringLiteral("p2")), b) && a == b)
    found << QStringLiteral("the cylinder's axis has no length: its start and end are the same point.");
  if (type == QLatin1String("level")) {
    const Point n = pointOf(selector.value(QStringLiteral("normal")));
    if (!(dot(n, n) > 0))
      found << QStringLiteral("the level's up direction (its normal) has no length.");
  }
  if (type == QLatin1String("surface")) {
    static const QRegularExpression kWord(QStringLiteral(R"(^[A-Za-z0-9_][A-Za-z0-9_.\-]*$)"));
    const QString name = surfaceName(selector);
    if (name.isEmpty())
      found << QStringLiteral("choose the STL whose inside or outside it is.");
    else if (!kWord.match(name).hasMatch())
      found << QStringLiteral("the STL %1 has a name OpenFOAM cannot read: rename it with letters, digits, _, -, and . only.").arg(name);
    if (!(surfaceScale(selector) > 0))
      found << QStringLiteral("the STL's scale must be above 0.");
  }
  return found;
}

double surfaceScale(const QJsonObject &selector) { return selector.value(QStringLiteral("scale")).toDouble(1); }

Point surfaceTranslate(const QJsonObject &selector) { return pointOf(selector.value(QStringLiteral("translate"))); }

bool surfaceMoved(const QJsonObject &selector) {
  return surfaceScale(selector) != 1 || surfaceTranslate(selector) != Point{};
}

QString surfaceCopyName(const QJsonObject &selector) {
  const QString name = surfaceName(selector);
  if (!surfaceMoved(selector))
    return name;
  const Point t = surfaceTranslate(selector);
  const QByteArray placement = QStringLiteral("%1 %2 %3 %4")
                                   .arg(surfaceScale(selector), 0, 'g', 17)
                                   .arg(t[0], 0, 'g', 17)
                                   .arg(t[1], 0, 'g', 17)
                                   .arg(t[2], 0, 'g', 17)
                                   .toUtf8();
  return name + QStringLiteral("_moved_") +
         QString::fromLatin1(QCryptographicHash::hash(placement, QCryptographicHash::Sha1).toHex().left(8));
}

QList<Handle> handles(const QJsonObject &selector, const Point &frameCentre, double frameHalfDiagonal) {
  const QString type = selector.value(QStringLiteral("type")).toString();
  QList<Handle> list;
  const auto moving = [&list](const Point &at) {
    for (int i = 0; i < 3; ++i)
      list.append({at, axis(i), QStringLiteral("move")});
  };
  if (type == QLatin1String("box")) {
    const Point low = pointOf(selector.value(QStringLiteral("min")));
    const Point high = pointOf(selector.value(QStringLiteral("max")));
    const Point middle = times(add(low, high), 0.5);
    for (int side = 0; side < 6; ++side) {
      const int i = side / 2;
      Point at = middle;
      at[i] = side % 2 == 0 ? low[i] : high[i];
      list.append({at, times(axis(i), side % 2 == 0 ? -1 : 1), QStringLiteral("resize")});
    }
    moving(middle);
  } else if (type == QLatin1String("sphere")) {
    const Point centre = pointOf(selector.value(QStringLiteral("centre")));
    moving(centre);
    list.append({add(centre, times(kDiagonal, selector.value(QStringLiteral("radius")).toDouble())), kDiagonal, QStringLiteral("resize")});
  } else if (type == QLatin1String("cylinder")) {
    const Point p1 = pointOf(selector.value(QStringLiteral("p1")));
    const Point p2 = pointOf(selector.value(QStringLiteral("p2")));
    const Point middle = times(add(p1, p2), 0.5);
    const Point along = unit(sub(p2, p1));
    moving(middle);
    list.append({p1, times(along, -1), QStringLiteral("resize")});
    list.append({p2, along, QStringLiteral("resize")});
    const Point out = across(along);
    list.append({add(middle, times(out, selector.value(QStringLiteral("radius")).toDouble())), out, QStringLiteral("resize")});
  } else if (type == QLatin1String("level")) {
    // Up and down along its normal; tilting is by its numbers
    list.append({pointOf(selector.value(QStringLiteral("point"))), unit(pointOf(selector.value(QStringLiteral("normal")))),
                 QStringLiteral("move")});
  } else if (type == QLatin1String("surface")) {
    const Point centre = add(frameCentre, surfaceTranslate(selector));
    moving(centre);
    list.append({add(centre, times(kDiagonal, surfaceScale(selector) * frameHalfDiagonal)), kDiagonal, QStringLiteral("resize")});
    const Point outside = pointOf(selector.value(QStringLiteral("outsidePoint")));
    for (int i = 0; i < 3; ++i)
      list.append({outside, axis(i), QStringLiteral("point")});
  }
  return list;
}

QJsonObject dragged(const QJsonObject &selector, int handle, double distance, const Point &frameCentre, double frameHalfDiagonal,
                    double step) {
  Q_UNUSED(frameCentre)
  // Divided rather than multiplied by a fine step, so 0.15 is 0.15 and not 0.15000000000000002
  const auto snap = [step](double value) {
    if (!(step > 0))
      return value;
    return step < 1 ? std::round(value / step) / std::round(1 / step) : std::round(value / step) * step;
  };
  // A size on a multiple of the step, and never below the smallest
  const auto size = [&snap, step](double value) { return std::max(snap(value), step > 0 ? step : kSmallest); };
  const QString type = selector.value(QStringLiteral("type")).toString();
  QJsonObject next = selector;
  // A coordinate of a point moved, landing on the step
  const auto shift = [&next, &snap, distance](const QString &key, int i) {
    Point p = pointOf(next.value(key));
    p[i] = snap(p[i] + distance);
    next.insert(key, point(p));
  };
  if (type == QLatin1String("box")) {
    Point low = pointOf(selector.value(QStringLiteral("min")));
    Point high = pointOf(selector.value(QStringLiteral("max")));
    if (handle >= 0 && handle < 6) {
      const int i = handle / 2;
      const double smallest = step > 0 ? step : kSmallest;
      if (handle % 2 == 0)
        low[i] = std::min(snap(low[i] - distance), high[i] - smallest);
      else
        high[i] = std::max(snap(high[i] + distance), low[i] + smallest);
    } else if (handle >= 6 && handle < 9) {
      // The min lands on the step, and the max moves as far
      const int i = handle - 6;
      const double moved = snap(low[i] + distance) - low[i];
      low[i] += moved;
      high[i] += moved;
    }
    next.insert(QStringLiteral("min"), point(low));
    next.insert(QStringLiteral("max"), point(high));
  } else if (type == QLatin1String("sphere")) {
    if (handle >= 0 && handle < 3)
      shift(QStringLiteral("centre"), handle);
    else if (handle == 3)
      next.insert(QStringLiteral("radius"), size(selector.value(QStringLiteral("radius")).toDouble() + distance));
  } else if (type == QLatin1String("cylinder")) {
    const Point p1 = pointOf(selector.value(QStringLiteral("p1")));
    const Point p2 = pointOf(selector.value(QStringLiteral("p2")));
    const Point along = unit(sub(p2, p1));
    const double length = std::sqrt(dot(sub(p2, p1), sub(p2, p1)));
    // The length lands on the step, and an end stops short of the other, so the axis
    // keeps its direction
    const double grow = size(length + distance) - length;
    if (handle >= 0 && handle < 3) {
      const double moved = snap(p1[handle] + distance) - p1[handle];
      Point a = p1, b = p2;
      a[handle] += moved;
      b[handle] += moved;
      next.insert(QStringLiteral("p1"), point(a));
      next.insert(QStringLiteral("p2"), point(b));
    } else if (handle == 3) {
      next.insert(QStringLiteral("p1"), point(sub(p1, times(along, grow))));
    } else if (handle == 4) {
      next.insert(QStringLiteral("p2"), point(add(p2, times(along, grow))));
    } else if (handle == 5) {
      next.insert(QStringLiteral("radius"), size(selector.value(QStringLiteral("radius")).toDouble() + distance));
    }
  } else if (type == QLatin1String("level")) {
    if (handle == 0) {
      // Its height along the normal lands on the step
      const Point n = unit(pointOf(selector.value(QStringLiteral("normal"))));
      const Point p = pointOf(selector.value(QStringLiteral("point")));
      const double height = dot(p, n);
      next.insert(QStringLiteral("point"), point(add(p, times(n, snap(height + distance) - height))));
    }
  } else if (type == QLatin1String("surface")) {
    if (handle >= 0 && handle < 3) {
      Point t = surfaceTranslate(selector);
      t[handle] = snap(t[handle] + distance);
      next.insert(QStringLiteral("translate"), point(t));
    } else if (handle == 3 && frameHalfDiagonal > 0) {
      const double scale = surfaceScale(selector) + distance / frameHalfDiagonal;
      next.insert(QStringLiteral("scale"), step > 0 ? std::max(std::round(scale * 100) / 100, 0.01) : std::max(scale, 1e-3));
    } else if (handle >= 4 && handle < 7) {
      shift(QStringLiteral("outsidePoint"), handle - 4);
    }
    // Unmoved, it has neither key
    if (surfaceTranslate(next) == Point{})
      next.remove(QStringLiteral("translate"));
    if (surfaceScale(next) == 1)
      next.remove(QStringLiteral("scale"));
  }
  return next;
}

bool selectsEverything(const QJsonObject &selector) {
  return selector.value(QStringLiteral("type")).toString() == QLatin1String("everything");
}

QString writeCellSource(const QJsonObject &selector, const IForkAdapter &adapter, DictNode &coeffs, QString *error) {
  const QString type = selector.value(QStringLiteral("type")).toString();
  if (type == QLatin1String("box")) {
    coeffs.set(QStringLiteral("box"), pointText(selector.value(QStringLiteral("min"))) + QLatin1Char(' ') +
                                          pointText(selector.value(QStringLiteral("max"))));
    return QStringLiteral("boxToCell");
  }
  if (type == QLatin1String("sphere")) {
    coeffs.set(adapter.name(ForkName::SphereCentreKey), pointText(selector.value(QStringLiteral("centre"))));
    coeffs.set(QStringLiteral("radius"), selector.value(QStringLiteral("radius")).toDouble());
    return QStringLiteral("sphereToCell");
  }
  if (type == QLatin1String("cylinder")) {
    coeffs.set(QStringLiteral("p1"), pointText(selector.value(QStringLiteral("p1"))));
    coeffs.set(QStringLiteral("p2"), pointText(selector.value(QStringLiteral("p2"))));
    coeffs.set(QStringLiteral("radius"), selector.value(QStringLiteral("radius")).toDouble());
    return QStringLiteral("cylinderToCell");
  }
  if (type == QLatin1String("surface")) {
    // Both forks' surfaceToCell require each of these (v2606 surfaceToCell.C get<>, 12
    // lookup). The cells connected to outsidePoints without crossing the surface are
    // outside, the rest inside, so the surface must be closed and the point outside it
    // and in the mesh. The file is the case's copy of the project's STL, which writing
    // the case makes (InitializationSurfaces), by $FOAM_CASE, which both expand
    const bool inside = selector.value(QStringLiteral("side")).toString() == QLatin1String("inside");
    coeffs.set(QStringLiteral("file"), QStringLiteral("\"$FOAM_CASE/%1\"").arg(CaseFile::selectorSurface(surfaceCopyName(selector))));
    coeffs.set(QStringLiteral("outsidePoints"), QLatin1Char('(') + pointText(selector.value(QStringLiteral("outsidePoint"))) +
                                                    QLatin1Char(')'));
    coeffs.set(QStringLiteral("includeCut"), QStringLiteral("false"));
    coeffs.set(QStringLiteral("includeInside"), inside ? QStringLiteral("true") : QStringLiteral("false"));
    coeffs.set(QStringLiteral("includeOutside"), inside ? QStringLiteral("false") : QStringLiteral("true"));
    coeffs.set(QStringLiteral("nearDistance"), -1);
    coeffs.set(QStringLiteral("curvature"), -100);
    return QStringLiteral("surfaceToCell");
  }
  if (type == QLatin1String("level")) {
    // A box far larger than any mesh, its top face in the plane: both forks' rotatedBoxToCell
    // take its corner and three edges (v2606 rotatedBoxToCell.C, 12 likewise)
    const Point n = unit(pointOf(selector.value(QStringLiteral("normal"))));
    const Point p = pointOf(selector.value(QStringLiteral("point")));
    const Point u = unit(cross(n, axis(std::abs(n[0]) < 0.9 ? 0 : 1)));
    const Point v = cross(n, u);
    const double half = kLevelReach;
    const Point origin = sub(sub(sub(p, times(u, half)), times(v, half)), times(n, 2 * half));
    const auto text = [](const Point &q) { return pointText(point(q)); };
    coeffs.set(QStringLiteral("origin"), text(origin));
    coeffs.set(QStringLiteral("i"), text(times(u, 2 * half)));
    coeffs.set(QStringLiteral("j"), text(times(v, 2 * half)));
    coeffs.set(QStringLiteral("k"), text(times(n, 2 * half)));
    return QStringLiteral("rotatedBoxToCell");
  }
  if (type == QLatin1String("cellZone")) {
    coeffs.set(QStringLiteral("zone"), selector.value(QStringLiteral("name")).toString());
    return QStringLiteral("zoneToCell");
  }
  if (error)
    *error = type == QLatin1String("everything") ? QStringLiteral("everything has no cell source")
                                                 : QStringLiteral("unknown selector \"%1\"").arg(type);
  return {};
}

} // namespace Selector
