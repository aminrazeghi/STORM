#include "InitializationSurfaces.h"

#include "StlFile.h"
#include "solvers/ICaseLayout.h"
#include "solvers/Selector.h"
#include "solvers/scope/ScopePath.h"

#include <QDir>
#include <QFile>
#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QMutex>
#include <QMutexLocker>

#include <cmath>

namespace {

struct Use {
  QString owner; // "Initialization damFill", "Porosity zone1"
  QString target;
  QJsonObject selector;
};

QList<Use> uses(const EffectiveCase &effective) {
  QList<Use> found;
  for (const EffectiveRegion &region : effective.regions) {
    for (const InitializationItem &item : region.initialization) {
      if (!Selector::surfaceName(item.selector).isEmpty())
        found.append({QStringLiteral("Initialization %1").arg(item.name),
                      ScopePath::item(region.name, QStringLiteral("initialization"), item.name) + QStringLiteral("/selector"),
                      item.selector});
    }
    for (const EffectiveAddon &addon : region.addons) {
      const QJsonObject selector = addon.params.value(QStringLiteral("selector")).toObject();
      if (addon.zoneFromSelector && !Selector::surfaceName(selector).isEmpty())
        found.append({addon.item, ScopePath::item(region.name, QStringLiteral("addons.") + addon.addon, addon.item) + QStringLiteral("/selector"),
                      selector});
    }
  }
  return found;
}

QByteArray contentsOf(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// The case's copy of a selector's STL: the file itself, or moved and scaled
QByteArray placedContents(const QString &file, const QJsonObject &selector) {
  if (!Selector::surfaceMoved(selector))
    return contentsOf(file);
  std::array<double, 3> centre{};
  double half = 0;
  if (!InitializationSurfaces::frame(file, centre, half))
    return {};
  return placedStl(file, centre, Selector::surfaceScale(selector), Selector::surfaceTranslate(selector), Selector::surfaceName(selector));
}

} // namespace

namespace InitializationSurfaces {

QStringList names(const EffectiveCase &effective) {
  QStringList list;
  for (const Use &use : uses(effective)) {
    const QString name = Selector::surfaceName(use.selector);
    if (!list.contains(name))
      list << name;
  }
  return list;
}

QString projectFile(const QString &projectDirectory, const QString &name) {
  return QDir(projectDirectory).filePath(QStringLiteral("geometry/") + name + QStringLiteral(".stl"));
}

QStringList available(const QString &projectDirectory) {
  QStringList list;
  const QFileInfoList files =
      QDir(QDir(projectDirectory).filePath(QStringLiteral("geometry"))).entryInfoList({QStringLiteral("*.stl"), QStringLiteral("*.STL")}, QDir::Files, QDir::Name);
  for (const QFileInfo &file : files)
    list << file.completeBaseName();
  return list;
}

bool frame(const QString &file, std::array<double, 3> &centre, double &halfDiagonal) {
  // Asked on every move of a drag, so kept while the file is unchanged
  struct Known {
    qint64 size = -1;
    QDateTime modified;
    std::array<double, 3> low{}, high{};
  };
  static QHash<QString, Known> known;
  static QMutex mutex;
  const QFileInfo info(file);
  std::array<double, 3> low{}, high{};
  {
    QMutexLocker lock(&mutex);
    const auto it = known.constFind(info.absoluteFilePath());
    if (it != known.cend() && it->size == info.size() && it->modified == info.lastModified()) {
      low = it->low;
      high = it->high;
    } else {
      if (!stlBounds(file, low, high))
        return false;
      known.insert(info.absoluteFilePath(), {info.size(), info.lastModified(), low, high});
    }
  }
  double squared = 0;
  for (int i = 0; i < 3; ++i) {
    centre[i] = 0.5 * (low[i] + high[i]);
    squared += (high[i] - low[i]) * (high[i] - low[i]);
  }
  halfDiagonal = 0.5 * std::sqrt(squared);
  return true;
}

QList<Issue> check(const EffectiveCase &effective, const QString &projectDirectory) {
  QList<Issue> issues;
  for (const Use &use : uses(effective)) {
    // A name OpenFOAM cannot read is the interpreter's error already
    if (!Selector::problems(use.selector).isEmpty())
      continue;
    const QString name = Selector::surfaceName(use.selector);
    const QString file = projectFile(projectDirectory, name);
    if (!QFile::exists(file)) {
      issues << Issue::error(QStringLiteral("%1: the project has no STL %2 (geometry/%2.stl).").arg(use.owner, name), use.target);
      continue;
    }
    const StlClosure closure = stlClosure(file);
    if (!closure.closed()) {
      issues << Issue::error(QStringLiteral("%1: %2 is not a closed surface (%3 open, %4 non-manifold, %5 turned edges), so it has "
                                            "no inside: setFields would select everything or nothing.")
                                 .arg(use.owner, name)
                                 .arg(closure.openEdges)
                                 .arg(closure.nonManifoldEdges)
                                 .arg(closure.misorientedEdges),
                             use.target);
      continue;
    }
    const QJsonArray point = use.selector.value(QStringLiteral("outsidePoint")).toArray();
    const std::array<double, 3> outside{point.at(0).toDouble(), point.at(1).toDouble(), point.at(2).toDouble()};
    // The point where it is against the file, unmoved
    std::array<double, 3> inFile = outside;
    std::array<double, 3> centre{};
    double half = 0;
    if (Selector::surfaceMoved(use.selector) && frame(file, centre, half)) {
      const std::array<double, 3> t = Selector::surfaceTranslate(use.selector);
      const double scale = Selector::surfaceScale(use.selector);
      for (int i = 0; i < 3; ++i)
        inFile[i] = centre[i] + (outside[i] - t[i] - centre[i]) / scale;
    }
    if (stlContains(file, inFile))
      issues << Issue::error(QStringLiteral("%1: the outside point (%2 %3 %4) is inside %5, which would swap inside and outside. Give a "
                                            "point of the mesh outside the surface.")
                                 .arg(use.owner)
                                 .arg(outside[0])
                                 .arg(outside[1])
                                 .arg(outside[2])
                                 .arg(name),
                             use.target);
  }
  return issues;
}

bool copy(const EffectiveCase &effective, const QString &projectDirectory, const QString &caseDirectory, QString *error) {
  QStringList written;
  for (const Use &use : uses(effective)) {
    const QString name = Selector::surfaceName(use.selector);
    const QString copyName = Selector::surfaceCopyName(use.selector);
    if (written.contains(copyName))
      continue;
    written << copyName;
    const QByteArray contents = placedContents(projectFile(projectDirectory, name), use.selector);
    if (contents.isEmpty()) {
      if (error)
        *error = QStringLiteral("The project has no STL %1 to copy into the case.").arg(name);
      return false;
    }
    const QString target = QDir(caseDirectory).filePath(CaseFile::selectorSurface(copyName));
    if (contentsOf(target) == contents)
      continue;
    QDir().mkpath(QFileInfo(target).absolutePath());
    QFile out(target);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate) || out.write(contents) != contents.size()) {
      if (error)
        *error = QStringLiteral("Cannot write %1.").arg(target);
      return false;
    }
  }
  return true;
}

} // namespace InitializationSurfaces
