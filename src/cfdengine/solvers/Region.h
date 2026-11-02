#ifndef REGION_H
#define REGION_H

#include <QJsonObject>
#include <QString>
#include <QVariantMap>
#include <QVector>

/**
 * BoundaryPatch — a patch of a region's mesh and what it is: "inlet", "outlet",
 * "wall", "symmetry", "patch", or "empty". Boundary conditions start from the type.
 */
struct BoundaryPatch {
  QString name;
  QString type;

  bool operator==(const BoundaryPatch &other) const { return name == other.name && type == other.type; }
};

/**
 * Region — one region of a case: a normal case has exactly one fluid region; a
 * conjugate heat transfer case has fluid and solid ones. values holds each module's
 * settings under "<module>.<setting>", such as "turbulence.model" or
 * "incompressibleFlow.nu"; a module uses its default for anything missing.
 */
struct Region {
  QString name = QStringLiteral("region0");
  // "fluid" or "solid"
  QString type = QStringLiteral("fluid");
  QVariantMap values;
  QVector<BoundaryPatch> patches;

  QVariant value(const QString &key, const QVariant &fallback = {}) const { return values.value(key, fallback); }
  // The patches of one type, in order
  QStringList patchesOfType(const QString &type) const;

  QJsonObject toJson() const;
  static Region fromJson(const QJsonObject &obj);

  bool operator==(const Region &other) const {
    return name == other.name && type == other.type && values == other.values && patches == other.patches;
  }
};

#endif // !REGION_H
