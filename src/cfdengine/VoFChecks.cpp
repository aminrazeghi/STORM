#include "VoFChecks.h"

#include "solvers/scope/ScopePath.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QMutex>

#include <cmath>

namespace {

double magnitude(const QJsonValue &value) {
  const QJsonArray array = value.toArray();
  if (array.size() != 3)
    return 0;
  return std::sqrt(array[0].toDouble() * array[0].toDouble() + array[1].toDouble() * array[1].toDouble() +
                   array[2].toDouble() * array[2].toDouble());
}

// A step written with one significant digit, rounded down: 0.0026 is 0.002
double roundedDown(double step) {
  if (!(step > 0))
    return 0;
  const double unit = std::pow(10.0, std::floor(std::log10(step)));
  return std::floor(step / unit) * unit;
}

QString seconds(double value) { return QString::number(value, 'g', 2) + QStringLiteral(" s"); }

QString millimetres(double metres) { return QString::number(metres * 1000, 'g', 2) + QStringLiteral(" mm"); }

} // namespace

namespace VoFChecks {

CheckMeshReport latestMeshReport(const QString &caseDirectory) {
  static QMutex mutex;
  static QString cachedPath;
  static QDateTime cachedTime;
  static CheckMeshReport cached;
  const QDir logs(QDir(caseDirectory).filePath(QStringLiteral("logs")));
  const QFileInfoList found = logs.entryInfoList({QStringLiteral("checkMesh-*.log")}, QDir::Files, QDir::Time);
  if (found.isEmpty())
    return {};
  const QFileInfo &newest = found.first();
  QMutexLocker lock(&mutex);
  if (newest.absoluteFilePath() == cachedPath && newest.lastModified() == cachedTime)
    return cached;
  QFile file(newest.absoluteFilePath());
  if (!file.open(QIODevice::ReadOnly))
    return {};
  cached = CheckMeshReport::parse(QString::fromUtf8(file.readAll()));
  cachedPath = newest.absoluteFilePath();
  cachedTime = newest.lastModified();
  return cached;
}

double capillaryTimeStep(double meanDensity, double sigma, double cellSize) {
  if (!(sigma > 0) || !(cellSize > 0) || !(meanDensity > 0))
    return 0;
  return std::sqrt(meanDensity * cellSize * cellSize * cellSize / (2 * M_PI * sigma));
}

double likelyLargestStep(const EffectiveCase &effective, const EffectiveRegion &region, const CheckMeshReport &mesh) {
  const double maxDeltaT = effective.caseValue(QStringLiteral("time/maxDeltaT"), 1).toDouble();
  const double maxCo = effective.caseValue(QStringLiteral("time/maxCo"), 1).toDouble();
  const double cellSize = mesh.smallestCellSize();
  // A fall through the domain's height along gravity
  double speed = 0;
  const QJsonArray g = region.option(QStringLiteral("gravity"), QStringLiteral("g")).toArray();
  std::array<double, 3> low{}, high{};
  if (g.size() == 3 && mesh.bounds(low, high)) {
    const double gravity = magnitude(g);
    if (gravity > 0) {
      double height = 0;
      for (int i = 0; i < 3; ++i)
        height += std::abs(g[i].toDouble() / gravity) * (high[i] - low[i]);
      speed = std::sqrt(gravity * height);
    }
  }
  // The speeds it starts with
  if (const EffectiveField *velocity = region.field(QStringLiteral("U")))
    speed = std::max(speed, magnitude(velocity->internal));
  for (const InitializationItem &item : region.initialization)
    speed = std::max(speed, magnitude(item.values.value(QStringLiteral("U"))));
  if (!(speed > 0) || !(cellSize > 0))
    return maxDeltaT;
  return std::min(maxDeltaT, maxCo * cellSize / speed);
}

QList<Issue> check(const EffectiveCase &effective, const CheckMeshReport &mesh) {
  QList<Issue> issues;
  const double cellSize = mesh.smallestCellSize();
  if (!(cellSize > 0))
    return issues;
  for (const EffectiveRegion &region : effective.regions) {
    if (!region.hasModule(QStringLiteral("vof")))
      continue;
    // Refinement splits hexahedra in all three directions (hexRef8): not a 2-D mesh, and
    // not the split cells snappyHexMesh leaves around its surfaces
    if (region.option(QStringLiteral("vof"), QStringLiteral("refineInterface")).toBool()) {
      const QString target = ScopePath::moduleOption(region.name, QStringLiteral("vof"), QStringLiteral("refineInterface"));
      if (mesh.geometricDirections.contains(QLatin1Char('0')))
        issues << Issue::warning(QStringLiteral("Refinement at the free surface needs a 3-D mesh: this one is 2-D %1, and the solver stops "
                                                "on it. Turn the refinement off, or mesh the case in 3-D.")
                                     .arg(mesh.geometricDirections),
                                 target);
      qint64 others = 0;
      for (const auto &[kind, count] : mesh.cellTypes) {
        if (kind != QLatin1String("hexahedra"))
          others += count;
      }
      if (others > 0)
        issues << Issue::warning(QStringLiteral("Refinement at the free surface splits hexahedra only, and %1 of the mesh's cells are other "
                                                "shapes (such as snappyHexMesh's split cells): the solver may stop on them. A block mesh "
                                                "of hexahedra refines.")
                                     .arg(others),
                                 target);
    }
    const EffectiveCollection *phases = region.collection(QStringLiteral("phases"));
    if (!phases)
      continue;
    // The pair with the tightest limit
    double limit = 0;
    QString pairName;
    for (auto it = phases->pairs.cbegin(); it != phases->pairs.cend(); ++it) {
      const QStringList names = it.key().split(QLatin1Char('+'));
      double densities = 0;
      int found = 0;
      for (const EffectiveItem &phase : phases->items) {
        if (names.contains(phase.name)) {
          densities += phase.material.value(QStringLiteral("rho")).toDouble();
          ++found;
        }
      }
      if (found != 2)
        continue;
      const double step = capillaryTimeStep(densities / 2, it.value().value(QStringLiteral("sigma")).toDouble(), cellSize);
      if (step > 0 && (limit == 0 || step < limit)) {
        limit = step;
        pairName = QString(it.key()).replace(QLatin1Char('+'), QStringLiteral(" and "));
      }
    }
    if (!(limit > 0))
      continue;
    const double step = likelyLargestStep(effective, region, mesh);
    if (step <= limit)
      continue;
    issues << Issue::warning(
        QStringLiteral("Surface tension between %1 needs steps below about %2 on the smallest cells (%3): the step can reach %4 "
                       "here. Set Run → Largest time step to %5, or the interface may wobble and a bubble or drop move too slowly "
                       "(the capillary limit, sqrt(rho dx^3 / (2 pi sigma))).")
            .arg(pairName, seconds(limit), millimetres(cellSize), seconds(step), QString::number(roundedDown(limit), 'g', 1)),
        QStringLiteral("case/time/maxDeltaT"));
  }
  return issues;
}

} // namespace VoFChecks
