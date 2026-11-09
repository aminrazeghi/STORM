#include "EffectiveCase.h"

#include "scope/ScopePath.h"

QStringList EffectiveCollection::itemNames() const {
  QStringList names;
  for (const EffectiveItem &item : items)
    names << item.name;
  return names;
}

const EffectiveField *EffectiveRegion::field(const QString &name) const {
  for (const EffectiveField &candidate : fields) {
    if (candidate.name == name)
      return &candidate;
  }
  return nullptr;
}

QStringList EffectiveRegion::fieldNames() const {
  QStringList names;
  for (const EffectiveField &candidate : fields)
    names << candidate.name;
  return names;
}

const EffectiveCollection *EffectiveRegion::collection(const QString &name) const {
  for (const EffectiveCollection &candidate : collections) {
    if (candidate.name == name)
      return &candidate;
  }
  return nullptr;
}

bool EffectiveRegion::fixesPressure() const {
  for (const EffectivePatch &patch : patches) {
    for (const QString &pressure : {QStringLiteral("p"), QStringLiteral("p_rgh")}) {
      if (patch.bcs.contains(pressure) && patch.bcs.value(pressure).constrains == QLatin1String("value"))
        return true;
    }
  }
  return false;
}

const EffectiveRegion *EffectiveCase::region(const QString &name) const {
  for (const EffectiveRegion &candidate : regions) {
    if (candidate.name == name)
      return &candidate;
  }
  return nullptr;
}

QJsonValue EffectiveCase::caseValue(const QString &key, const QJsonValue &fallback) const {
  const QJsonValue value = caseValues.value(QStringLiteral("case/") + key, QJsonValue(QJsonValue::Undefined));
  return value.isUndefined() ? fallback : value;
}

bool EffectiveCase::applies(const QString &path) const {
  if (applicablePaths.contains(path))
    return true;
  for (const QString &prefix : applicablePrefixes) {
    if (ScopePath::isWithin(path, prefix))
      return true;
  }
  return false;
}
