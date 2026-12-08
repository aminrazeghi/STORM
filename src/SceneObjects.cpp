#include "SceneObjects.h"

namespace SceneObjects {

namespace {

struct Prefix {
  Kind kind;
  const char *text;
};
const Prefix kPrefixes[] = {{Kind::Stl, "stl:"},   {Kind::Part, "part:"},     {Kind::Cad, "cad:"},
                            {Kind::Body, "body:"}, {Kind::Region, "region:"}, {Kind::Patch, "patch:"}};

// The region a mesh patch is in, <region>/<patch>; empty for a mesh of one region
QString regionOfPatch(const QString &patch) {
  const qsizetype slash = patch.indexOf(QLatin1Char('/'));
  return slash > 0 ? patch.left(slash) : QString();
}

} // namespace

Key parse(const QString &key) {
  for (const Prefix &prefix : kPrefixes) {
    const QLatin1String text(prefix.text);
    if (!key.startsWith(text))
      continue;
    const QString rest = key.mid(text.size());
    Key parsed;
    parsed.kind = prefix.kind;
    if (prefix.kind == Kind::Part || prefix.kind == Kind::Body) {
      // An STL's id has no slash; a part's name may
      const qsizetype slash = rest.indexOf(QLatin1Char('/'));
      if (slash <= 0 || slash == rest.size() - 1)
        return {};
      parsed.owner = rest.left(slash);
      parsed.piece = rest.mid(slash + 1);
      if (prefix.kind == Kind::Body) {
        bool ok = false;
        const int index = parsed.piece.toInt(&ok);
        if (!ok || index < 0)
          return {};
      }
    } else {
      parsed.owner = rest;
    }
    return parsed.owner.isEmpty() ? Key{} : parsed;
  }
  return {};
}

QString stlKey(const QString &id) { return QStringLiteral("stl:") + id; }
QString partKey(const QString &id, const QString &part) { return QStringLiteral("part:%1/%2").arg(id, part); }
QString cadKey(const QString &id) { return QStringLiteral("cad:") + id; }
QString bodyKey(const QString &id, int index) { return QStringLiteral("body:%1/%2").arg(id).arg(index); }
QString regionKey(const QString &region) { return QStringLiteral("region:") + region; }
QString patchKey(const QString &patch) { return QStringLiteral("patch:") + patch; }

bool contains(const QString &container, const QString &key) {
  if (container == key)
    return true;
  const Key outer = parse(container), inner = parse(key);
  if (!outer.isValid() || !inner.isValid())
    return false;
  switch (outer.kind) {
  case Kind::Stl:
    return inner.kind == Kind::Part && inner.owner == outer.owner;
  case Kind::Cad:
    return inner.kind == Kind::Body && inner.owner == outer.owner;
  case Kind::Region:
    return inner.kind == Kind::Patch && regionOfPatch(inner.owner) == outer.owner;
  default:
    return false;
  }
}

bool coveredBy(const QStringList &keys, const QString &key) {
  for (const QString &container : keys) {
    if (contains(container, key))
      return true;
  }
  return false;
}

bool isGeometry(const QString &key) {
  switch (parse(key).kind) {
  case Kind::Stl:
  case Kind::Part:
  case Kind::Cad:
  case Kind::Body:
    return true;
  default:
    return false;
  }
}

Look Inspection::look(const QString &leaf, bool ownVisible, const QStringList &selection) const {
  if (!ownVisible)
    return Look::Hidden;
  if (isolating() && !coveredBy(isolated, leaf))
    return Look::Hidden;
  if (!xray || coveredBy(selection, leaf))
    return Look::Normal;
  if (scope == QLatin1String("geometry"))
    return isGeometry(leaf) ? Look::Ghost : Look::Normal;
  if (scope == QLatin1String("mesh"))
    return isGeometry(leaf) ? Look::Normal : Look::Ghost;
  return Look::Ghost;
}

bool Inspection::pickable(const QString &leaf, bool ownVisible, const QStringList &selection) const {
  switch (look(leaf, ownVisible, selection)) {
  case Look::Hidden:
    return false;
  case Look::Ghost:
    return ghostsPickable;
  case Look::Normal:
    return true;
  }
  return true;
}

void Inspection::keepIsolated(const QStringList &existing) {
  QStringList kept;
  for (const QString &key : std::as_const(isolated)) {
    if (existing.contains(key))
      kept << key;
  }
  isolated = kept;
}

QString PickCycle::pick(const QPoint &position, const QStringList &candidates, int tolerance) {
  if (candidates.isEmpty()) {
    reset();
    return {};
  }
  const QPoint moved = position - m_position;
  const bool sameSpot = std::abs(moved.x()) <= tolerance && std::abs(moved.y()) <= tolerance;
  if (sameSpot && candidates == m_candidates && m_index >= 0)
    m_index = (m_index + 1) % int(candidates.size());
  else
    m_index = 0;
  m_position = position;
  m_candidates = candidates;
  return m_candidates.at(m_index);
}

void PickCycle::reset() {
  m_position = QPoint(-100000, -100000);
  m_candidates.clear();
  m_index = -1;
}

} // namespace SceneObjects
