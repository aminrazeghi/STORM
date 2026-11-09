#ifndef SCOPEPATH_H
#define SCOPEPATH_H

#include <QString>
#include <QStringList>

/**
 * Paths of the scope tree and its values: segments joined by '/', such as
 * "regions/fluid/patches/inlet/U/type" or "case/time/endTime". A segment never
 * holds a '/'; names of regions, patches, and items are OpenFOAM words.
 *
 *   case/<group>/<key>                              case-wide settings
 *   regions/<r>/type | material
 *   regions/<r>/modules/<module>/<option>
 *   regions/<r>/initialFields/<field>               uniform internal values
 *   regions/<r>/patches/<p>/role | preset/<input>
 *   regions/<r>/patches/<p>/<field>/type | <param>
 *   regions/<r>/<collection>/<item>/<key>           phases, initialization, addons.<id>
 *   regions/<r>/pairs/<collection>/<a>+<b>/<option>  a and b sorted
 *   interfaces/<a>_to_<b>/<field>/<param>
 */
namespace ScopePath {

inline QString join(const QStringList &segments) { return segments.join(QLatin1Char('/')); }
inline QStringList split(const QString &path) { return path.split(QLatin1Char('/'), Qt::SkipEmptyParts); }

// Whether path is prefix or below it, segment by segment: "a/bc" is not below "a/b"
inline bool isWithin(const QString &path, const QString &prefix) {
  if (prefix.isEmpty())
    return true;
  return path == prefix || path.startsWith(prefix + QLatin1Char('/'));
}

inline QString region(const QString &name) { return QStringLiteral("regions/") + name; }
inline QString patch(const QString &regionName, const QString &patchName) {
  return region(regionName) + QStringLiteral("/patches/") + patchName;
}
inline QString item(const QString &regionName, const QString &collection, const QString &itemName) {
  return region(regionName) + QLatin1Char('/') + collection + QLatin1Char('/') + itemName;
}
inline QString moduleOption(const QString &regionName, const QString &module, const QString &option) {
  return region(regionName) + QStringLiteral("/modules/") + module + QLatin1Char('/') + option;
}
// The key of a pair of items, the same whichever comes first
inline QString pairKey(const QString &a, const QString &b) {
  return a < b ? a + QLatin1Char('+') + b : b + QLatin1Char('+') + a;
}
inline QString pair(const QString &regionName, const QString &collection, const QString &a, const QString &b) {
  return region(regionName) + QStringLiteral("/pairs/") + collection + QLatin1Char('/') + pairKey(a, b);
}

} // namespace ScopePath

#endif // !SCOPEPATH_H
