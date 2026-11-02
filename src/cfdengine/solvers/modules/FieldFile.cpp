#include "FieldFile.h"

QString regionFile(const CaseModel &model, const Region &region, const QString &path) {
  if (model.regions.size() <= 1)
    return path;
  const int slash = path.indexOf(QLatin1Char('/'));
  return path.left(slash) + QLatin1Char('/') + region.name + path.mid(slash);
}

void writeField(DictBuilder &builder, const CaseModel &model, const Region &region, const FieldSpec &field,
                const QString &internalValue,
                const std::function<void(DictNode &condition, const BoundaryPatch &patch)> &condition) {
  DictFile &file = builder.file(regionFile(model, region, QStringLiteral("0/") + field.name), field.foamClass,
                                QStringLiteral("0"));
  file.root.set(QStringLiteral("dimensions"), field.dimensions);
  file.root.set(QStringLiteral("internalField"), QStringLiteral("uniform ") + internalValue);
  DictNode &boundary = file.root.sub(QStringLiteral("boundaryField"));
  for (const BoundaryPatch &patch : region.patches) {
    DictNode &entry = boundary.sub(patch.name);
    if (patch.type == QLatin1String("empty"))
      entry.set(QStringLiteral("type"), QStringLiteral("empty"));
    else if (patch.type == QLatin1String("symmetry"))
      entry.set(QStringLiteral("type"), QStringLiteral("symmetry"));
    else
      condition(entry, patch);
  }
}

bool isSteadyCase(const DictBuilder &builder, const CaseModel &model, const Region &region) {
  const DictFile *schemes = builder.find(regionFile(model, region, QStringLiteral("system/fvSchemes")));
  const DictNode *ddt = schemes ? schemes->root.child(QStringLiteral("ddtSchemes")) : nullptr;
  return ddt && ddt->value(QStringLiteral("default")) == QLatin1String("steadyState");
}

QString convectionScheme(bool steady, const QString &scheme) {
  return steady ? QStringLiteral("bounded ") + scheme : scheme;
}

DictNode &linearSolver(DictBuilder &builder, const CaseModel &model, const Region &region, const QString &key) {
  return builder.file(regionFile(model, region, QStringLiteral("system/fvSolution")))
      .root.sub(QStringLiteral("solvers"))
      .sub(key);
}

bool hasFixedPressure(const Region &region) {
  for (const BoundaryPatch &patch : region.patches) {
    if (patch.type == QLatin1String("outlet"))
      return true;
  }
  return false;
}
