#include "ScopeTree.h"

#include <QJsonArray>

namespace {

QJsonObject collectionsJson(const QMap<QString, QStringList> &collections) {
  QJsonObject obj;
  for (auto it = collections.cbegin(); it != collections.cend(); ++it)
    obj[it.key()] = QJsonArray::fromStringList(it.value());
  return obj;
}

QMap<QString, QStringList> collectionsFromJson(const QJsonObject &obj) {
  QMap<QString, QStringList> collections;
  for (auto it = obj.begin(); it != obj.end(); ++it) {
    QStringList items;
    for (const QJsonValue &item : it.value().toArray())
      items << item.toString();
    collections.insert(it.key(), items);
  }
  return collections;
}

} // namespace

RegionScope *ScopeTree::region(const QString &name) {
  for (RegionScope &region : regions) {
    if (region.name == name)
      return &region;
  }
  return nullptr;
}

const RegionScope *ScopeTree::region(const QString &name) const {
  for (const RegionScope &region : regions) {
    if (region.name == name)
      return &region;
  }
  return nullptr;
}

QJsonObject ScopeTree::toJson() const {
  QJsonArray regionArray;
  for (const RegionScope &region : regions) {
    QJsonObject obj{{QStringLiteral("name"), region.name},
                    {QStringLiteral("type"), region.type},
                    {QStringLiteral("patches"), QJsonArray::fromStringList(region.patches)}};
    if (!region.collections.isEmpty())
      obj[QStringLiteral("collections")] = collectionsJson(region.collections);
    regionArray.append(obj);
  }
  return {{QStringLiteral("regions"), regionArray}, {QStringLiteral("collections"), collectionsJson(collections)}};
}

ScopeTree ScopeTree::fromJson(const QJsonObject &obj) {
  ScopeTree tree;
  const QJsonArray regionArray = obj.value(QStringLiteral("regions")).toArray();
  if (!regionArray.isEmpty()) {
    tree.regions.clear();
    for (const QJsonValue &entry : regionArray) {
      const QJsonObject regionObj = entry.toObject();
      RegionScope region;
      region.name = regionObj.value(QStringLiteral("name")).toString(region.name);
      region.type = regionObj.value(QStringLiteral("type")).toString(region.type);
      for (const QJsonValue &patch : regionObj.value(QStringLiteral("patches")).toArray())
        region.patches << patch.toString();
      region.collections = collectionsFromJson(regionObj.value(QStringLiteral("collections")).toObject());
      tree.regions.append(region);
    }
  }
  tree.collections = collectionsFromJson(obj.value(QStringLiteral("collections")).toObject());
  return tree;
}
