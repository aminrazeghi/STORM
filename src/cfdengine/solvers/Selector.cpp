#include "Selector.h"

#include "DictTemplate.h"
#include "ForkAdapter.h"
#include "ICaseLayout.h"

#include <QJsonArray>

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

} // namespace

namespace Selector {

QJsonObject box(const std::array<double, 3> &min, const std::array<double, 3> &max) {
  return {{QStringLiteral("type"), QStringLiteral("box")}, {QStringLiteral("min"), point(min)}, {QStringLiteral("max"), point(max)}};
}

bool boxCorners(const QJsonObject &selector, std::array<double, 3> &min, std::array<double, 3> &max) {
  return selector.value(QStringLiteral("type")).toString() == QLatin1String("box") &&
         readPoint(selector.value(QStringLiteral("min")), min) && readPoint(selector.value(QStringLiteral("max")), max);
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
    // Both forks' surfaceToCell read these, and require each (v2606, 12)
    // TODO(verify): the surface must be in constant/triSurface under this name, as
    // meshing leaves it; meshing renames surfaces OpenFOAM cannot read
    const bool inside = selector.value(QStringLiteral("side")).toString() == QLatin1String("inside");
    coeffs.set(QStringLiteral("file"), QLatin1Char('"') + CaseFile::triSurface(selector.value(QStringLiteral("geometry")).toString()) +
                                           QLatin1Char('"'));
    coeffs.set(QStringLiteral("outsidePoints"), QLatin1Char('(') + pointText(selector.value(QStringLiteral("outsidePoint"))) +
                                                    QLatin1Char(')'));
    coeffs.set(QStringLiteral("includeCut"), QStringLiteral("false"));
    coeffs.set(QStringLiteral("includeInside"), inside ? QStringLiteral("true") : QStringLiteral("false"));
    coeffs.set(QStringLiteral("includeOutside"), inside ? QStringLiteral("false") : QStringLiteral("true"));
    coeffs.set(QStringLiteral("nearDistance"), -1);
    coeffs.set(QStringLiteral("curvature"), -100);
    return QStringLiteral("surfaceToCell");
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
