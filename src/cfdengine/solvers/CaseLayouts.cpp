#include "CaseLayouts.h"

std::unique_ptr<ICaseLayout> ICaseLayout::create(const QString &kind) {
  if (kind == QLatin1String("multiRegion"))
    return std::make_unique<MultiRegionLayout>();
  return std::make_unique<SingleRegionLayout>();
}

QString SingleRegionLayout::pathFor(const QString &file, const QString &) const { return file; }

QString MultiRegionLayout::pathFor(const QString &file, const QString &region) const {
  if (region.isEmpty())
    return file;
  const int slash = file.indexOf(QLatin1Char('/'));
  if (slash < 0)
    return file;
  return file.left(slash) + QLatin1Char('/') + region + file.mid(slash);
}

namespace CaseFile {

QString controlDict() { return QStringLiteral("system/controlDict"); }
QString fvSchemes() { return QStringLiteral("system/fvSchemes"); }
QString fvSolution() { return QStringLiteral("system/fvSolution"); }
QString decomposeParDict() { return QStringLiteral("system/decomposeParDict"); }
QString boundary() { return QStringLiteral("constant/polyMesh/boundary"); }
QString setFieldsDict() { return QStringLiteral("system/setFieldsDict"); }
QString topoSetDict() { return QStringLiteral("system/topoSetDict"); }
QString g() { return QStringLiteral("constant/g"); }
QString dynamicMeshDict() { return QStringLiteral("constant/dynamicMeshDict"); }
QString caseParameters() { return QStringLiteral("system/caseParameters"); }
QString triSurface(const QString &name) { return QStringLiteral("constant/triSurface/") + name + QStringLiteral(".stl"); }
QString selectorSurface(const QString &name) { return QStringLiteral("constant/triSurface/selectors/") + name + QStringLiteral(".stl"); }
QString field(const QString &name) { return QStringLiteral("0/") + name; }

QString initialTime() { return QStringLiteral("0"); }
QString originalInitialTime() { return QStringLiteral("0.orig"); }

QString originalField(const QString &path) {
  return path.startsWith(QLatin1String("0/")) ? originalInitialTime() + path.mid(1) : path;
}

QString workingField(const QString &path) {
  return path.startsWith(QLatin1String("0.orig/")) ? initialTime() + path.mid(originalInitialTime().size()) : path;
}

QString location(const QString &file) { return file.section(QLatin1Char('/'), 0, 0); }

} // namespace CaseFile
