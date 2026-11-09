#ifndef SCOPETREE_H
#define SCOPETREE_H

#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

/**
 * RegionScope — one region of the case and what it holds: its patches, from the mesh,
 * and the items of each collection, such as its phases ("phases"), initialization
 * items ("initialization"), or the instances of an addon ("addons.passiveScalar").
 * Settings are not here but in the ValueStore, under the region's path.
 */
struct RegionScope {
  QString name = QStringLiteral("fluid");
  // "fluid" or "solid"
  QString type = QStringLiteral("fluid");
  QStringList patches;
  QMap<QString, QStringList> collections;

  QStringList items(const QString &collection) const { return collections.value(collection); }

  bool operator==(const RegionScope &other) const {
    return name == other.name && type == other.type && patches == other.patches && collections == other.collections;
  }
};

/**
 * ScopeTree — the shape of a case: its regions, and collections of the case as a
 * whole. A single-region case is one fluid region; there is no other path for it.
 * Interfaces between regions are not stored: they follow from the regions and the
 * solver's blueprint.
 */
struct ScopeTree {
  QVector<RegionScope> regions{RegionScope()};
  QMap<QString, QStringList> collections;

  RegionScope *region(const QString &name);
  const RegionScope *region(const QString &name) const;

  QJsonObject toJson() const;
  static ScopeTree fromJson(const QJsonObject &obj);

  bool operator==(const ScopeTree &other) const { return regions == other.regions && collections == other.collections; }
};

#endif // !SCOPETREE_H
