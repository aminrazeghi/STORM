#include "ValueStore.h"

#include "ScopePath.h"

void ValueStore::set(const QString &path, const QJsonValue &value) {
  if (value.isUndefined())
    m_values.remove(path);
  else
    m_values.insert(path, value);
}

void ValueStore::removeWithin(const QString &prefix) {
  for (const QString &path : paths(prefix))
    m_values.remove(path);
}

void ValueStore::renameWithin(const QString &from, const QString &to) {
  if (from == to)
    return;
  QMap<QString, QJsonValue> moved;
  for (const QString &path : paths(from)) {
    moved.insert(to + path.mid(from.size()), m_values.value(path));
    m_values.remove(path);
  }
  for (auto it = moved.cbegin(); it != moved.cend(); ++it)
    m_values.insert(it.key(), it.value());
}

QStringList ValueStore::paths(const QString &prefix) const {
  QStringList list;
  for (auto it = m_values.cbegin(); it != m_values.cend(); ++it) {
    if (ScopePath::isWithin(it.key(), prefix))
      list << it.key();
  }
  return list;
}

QJsonObject ValueStore::toJson() const {
  QJsonObject obj;
  for (auto it = m_values.cbegin(); it != m_values.cend(); ++it)
    obj.insert(it.key(), it.value());
  return obj;
}

ValueStore ValueStore::fromJson(const QJsonObject &obj) {
  ValueStore store;
  for (auto it = obj.begin(); it != obj.end(); ++it)
    store.m_values.insert(it.key(), it.value());
  return store;
}
