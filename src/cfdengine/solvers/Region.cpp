#include "Region.h"

#include <QJsonArray>

QStringList Region::patchesOfType(const QString &patchType) const {
  QStringList names;
  for (const BoundaryPatch &patch : patches) {
    if (patch.type == patchType)
      names << patch.name;
  }
  return names;
}

QJsonObject Region::toJson() const {
  QJsonArray patchArray;
  for (const BoundaryPatch &patch : patches)
    patchArray.append(QJsonObject{{QStringLiteral("name"), patch.name}, {QStringLiteral("type"), patch.type}});
  return {{QStringLiteral("name"), name},
          {QStringLiteral("type"), type},
          {QStringLiteral("values"), QJsonObject::fromVariantMap(values)},
          {QStringLiteral("patches"), patchArray}};
}

Region Region::fromJson(const QJsonObject &obj) {
  Region region;
  region.name = obj.value(QStringLiteral("name")).toString(region.name);
  region.type = obj.value(QStringLiteral("type")).toString(region.type);
  region.values = obj.value(QStringLiteral("values")).toObject().toVariantMap();
  for (const QJsonValue &entry : obj.value(QStringLiteral("patches")).toArray()) {
    const QJsonObject patch = entry.toObject();
    region.patches.append({patch.value(QStringLiteral("name")).toString(), patch.value(QStringLiteral("type")).toString()});
  }
  return region;
}
