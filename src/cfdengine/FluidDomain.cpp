#include "FluidDomain.h"

#include <QDir>
#include <QRegularExpression>
#include <QObject>
#include <QSet>

#include <cmath>

#ifdef RYUJIN_HAS_FLUIDX
#include <fluidx/Extractor.hpp>

#include <exception>
#include <limits>
#include <optional>
#endif

namespace {

QVariantList toList(const std::array<double, 3> &point) {
  return {point[0], point[1], point[2]};
}

#ifdef RYUJIN_HAS_FLUIDX
// How far along the ray from origin the surface is first crossed (Moller-Trumbore), or
// infinity
double distanceToSurface(const fluidx::TriangleMesh &mesh, const fluidx::Point3 &origin, const fluidx::Point3 &direction) {
  double nearest = std::numeric_limits<double>::infinity();
  for (const auto &triangle : mesh.triangles) {
    const fluidx::Point3 &a = mesh.points[triangle[0]];
    const fluidx::Point3 edge1 = mesh.points[triangle[1]] - a;
    const fluidx::Point3 edge2 = mesh.points[triangle[2]] - a;
    const fluidx::Point3 p = fluidx::cross(direction, edge2);
    const double determinant = fluidx::dot(edge1, p);
    if (std::abs(determinant) < 1e-30)
      continue;
    const fluidx::Point3 t = origin - a;
    const double u = fluidx::dot(t, p) / determinant;
    if (u < 0 || u > 1)
      continue;
    const fluidx::Point3 q = fluidx::cross(t, edge1);
    const double v = fluidx::dot(direction, q) / determinant;
    if (v < 0 || u + v > 1)
      continue;
    const double distance = fluidx::dot(edge2, q) / determinant;
    if (distance > 0 && distance < nearest)
      nearest = distance;
  }
  return nearest;
}

// A point well inside the fluid, for snappyHexMesh. fluidx's own lies just inside a
// cap, in a cell the cap cuts at any useful refinement, and snappyHexMesh may then keep
// the outside. From each cap, inward, this goes halfway to the wall opposite, which in
// a bore is on its axis, and keeps the one with the most room.
std::optional<fluidx::Point3> deepLocation(const QString &stlFile, const std::vector<fluidx::OpeningInfo> &openings) {
  fluidx::TriangleMesh mesh;
  std::string error;
  if (!fluidx::readStlFile(QDir::toNativeSeparators(stlFile).toStdString(), mesh, error) || mesh.empty())
    return std::nullopt;
  std::optional<fluidx::Point3> best;
  double room = 0;
  for (const fluidx::OpeningInfo &opening : openings) {
    const fluidx::Point3 inward = fluidx::normalized(opening.normal * -1.0);
    if (fluidx::norm(inward) == 0)
      continue;
    // Off the cap itself, which the ray would otherwise cross at once
    const double start = 1e-6 * std::max(opening.diameter, 1e-12);
    const fluidx::Point3 origin = opening.centroid + inward * start;
    const double across = distanceToSurface(mesh, origin, inward);
    if (!std::isfinite(across) || across / 2 <= room)
      continue;
    const fluidx::Point3 middle = origin + inward * (across / 2);
    if (!fluidx::pointInsideClosedMesh(mesh, middle))
      continue;
    best = middle;
    room = across / 2;
  }
  return best;
}
#endif

} // namespace

QVariantMap FluidDomainResult::toVariant() const {
  QVariantMap map{{QStringLiteral("ok"), ok},
                  {QStringLiteral("errors"), errors},
                  {QStringLiteral("warnings"), warnings},
                  {QStringLiteral("volume"), volume},
                  {QStringLiteral("area"), area},
                  {QStringLiteral("watertight"), watertight},
                  {QStringLiteral("wallTriangles"), wallTriangles},
                  {QStringLiteral("openings"), openings}};
  if (hasLocation)
    map.insert(QStringLiteral("location"), toList(location));
  return map;
}

bool fluidDomainAvailable() {
#ifdef RYUJIN_HAS_FLUIDX
  return true;
#else
  return false;
#endif
}

QString fluidDomainRequestProblem(const FluidDomainRequest &request) {
  if (!fluidDomainAvailable())
    return QObject::tr("This build of Ryujin cannot extract fluid domains: it was built without fluidx.");
  if (request.openings.isEmpty() && !request.autoOpenings)
    return QObject::tr("Add at least one opening: a point on the rim of each place the fluid leaves the part.");
  static const QRegularExpression word(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
  const auto inUse = [](const std::array<double, 3> &point) {
    return std::isfinite(point[0]) && std::isfinite(point[1]) && std::isfinite(point[2]);
  };
  if (!inUse(request.seed))
    return QObject::tr("The point on a wetted wall is not a number.");
  QSet<QString> names{request.wallsName};
  for (const FluidOpening &opening : request.openings) {
    if (!word.match(opening.name).hasMatch())
      return QObject::tr("\"%1\" cannot name a patch: use letters, digits, and _, starting with a letter.").arg(opening.name);
    if (names.contains(opening.name))
      return opening.name == request.wallsName
                 ? QObject::tr("An opening cannot be called %1, which is the walls' name.").arg(opening.name)
                 : QObject::tr("Two openings are called %1.").arg(opening.name);
    names.insert(opening.name);
    if (!inUse(opening.point))
      return QObject::tr("The rim point of %1 is not a number.").arg(opening.name);
  }
  static const QStringList caps{QStringLiteral("auto"), QStringLiteral("planar"), QStringLiteral("fill"), QStringLiteral("disc")};
  if (!caps.contains(request.cap))
    return QObject::tr("Unknown cap \"%1\".").arg(request.cap);
  if (request.mode != QLatin1String("exact") && request.mode != QLatin1String("snappy"))
    return QObject::tr("Unknown mode \"%1\".").arg(request.mode);
  if (request.cap == QLatin1String("disc") && request.mode != QLatin1String("snappy"))
    return QObject::tr("An oversized disc leaves the surface open, which only the snappyHexMesh mode allows.");
  if (!(request.featureAngle > 0 && request.featureAngle < 180))
    return QObject::tr("The feature angle must be between 0 and 180 degrees.");
  if (!(std::isfinite(request.planarTolerance) && request.planarTolerance >= 0))
    return QObject::tr("The flatness tolerance cannot be negative.");
  return {};
}

FluidDomainResult extractFluidDomain(const FluidDomainRequest &request) {
  FluidDomainResult result;
  if (const QString problem = fluidDomainRequestProblem(request); !problem.isEmpty()) {
    result.errors << problem;
    return result;
  }
#ifdef RYUJIN_HAS_FLUIDX
  const auto point = [](const std::array<double, 3> &p) { return fluidx::Point3{p[0], p[1], p[2]}; };
  const auto array = [](const fluidx::Point3 &p) { return std::array<double, 3>{p.x, p.y, p.z}; };

  fluidx::ExtractionConfig config;
  config.seed = point(request.seed);
  for (const FluidOpening &opening : request.openings)
    config.openings.push_back({point(opening.point), opening.name.toStdString(), "patch"});
  config.cap = fluidx::parseCapMethod(request.cap.toStdString()).value_or(fluidx::CapMethod::Auto);
  config.mode = fluidx::parseMode(request.mode.toStdString()).value_or(fluidx::Mode::Exact);
  config.featureAngleDeg = request.featureAngle;
  config.planarTolerance = request.planarTolerance;
  config.autoOpenings = request.autoOpenings;
  config.wallsName = request.wallsName.toStdString();

  fluidx::ExtractionResult extracted;
  try {
    std::string error;
    auto extractor = fluidx::makeExtractor(QDir::toNativeSeparators(request.input).toStdString(), &error);
    if (!extractor) {
      result.errors << QString::fromStdString(error);
      return result;
    }
    QDir().mkpath(request.outputDir);
    extracted = extractor->extract(config, QDir::toNativeSeparators(request.outputDir).toStdString());
  } catch (const std::exception &e) {
    result.errors << QObject::tr("The extraction failed: %1").arg(QString::fromStdString(e.what()));
    return result;
  }

  for (const fluidx::Issue &issue : extracted.issues) {
    const QString message = QString::fromStdString(issue.message);
    if (issue.severity == fluidx::Issue::Severity::Error)
      result.errors << message;
    else if (issue.severity == fluidx::Issue::Severity::Warning) {
      // With no rims picked every opening is found, which the openings already say
      if (request.openings.isEmpty() && message.contains(QLatin1String("has no rim point")))
        continue;
      result.warnings << message;
    }
  }
  result.volume = extracted.report.volume;
  result.area = extracted.report.area;
  result.watertight = extracted.report.watertight;
  result.wallTriangles = extracted.report.wettedFaceCount;
  std::optional<fluidx::Point3> location;
  if (extracted.ok && extracted.stlPath)
    location = deepLocation(QString::fromStdString(extracted.stlPath->string()), extracted.openings);
  if (!location)
    location = extracted.report.locationInMesh;
  if (location) {
    result.hasLocation = true;
    result.location = array(*location);
  }
  // fluidx's extract leaves suggestedOnly unset: an opening no picked rim names was found
  QSet<QString> picked;
  for (const FluidOpening &opening : request.openings)
    picked.insert(opening.name);
  for (const fluidx::OpeningInfo &opening : extracted.openings) {
    const bool suggested = opening.suggestedOnly || !picked.contains(QString::fromStdString(opening.name));
    result.openings.append(QVariantMap{{QStringLiteral("name"), QString::fromStdString(opening.name)},
                                       {QStringLiteral("cap"), QString::fromStdString(fluidx::toString(opening.methodUsed))},
                                       {QStringLiteral("diameter"), opening.diameter},
                                       {QStringLiteral("centroid"), toList(array(opening.centroid))},
                                       {QStringLiteral("suggested"), suggested},
                                       // Only when fluidx rated it
                                       {QStringLiteral("confidence"), opening.suggestedOnly ? opening.confidence : -1.0}});
  }
  result.ok = extracted.ok && !extracted.hasErrors() && extracted.stlPath.has_value();
  if (result.ok)
    result.stlFile = QString::fromStdString(extracted.stlPath->string());
  else if (result.errors.isEmpty())
    result.errors << QObject::tr("The extraction wrote no surface.");
#endif
  return result;
}
