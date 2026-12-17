#include "ValueStore.h"

#include "ScopePath.h"

#include <QJsonArray>
#include <QJsonObject>

void ValueStore::set(const QString &path, const QJsonValue &value) {
  // An expression stays while its number does: a vector given a new x keeps y's
  const QJsonValue before = m_values.value(path);
  QMap<QString, QString> moved;
  for (auto it = m_expressions.begin(); it != m_expressions.end();) {
    if (keyPath(it.key()) != path) {
      ++it;
      continue;
    }
    const QString pointer = keyPointer(it.key());
    const std::optional<QString> now = value.isUndefined() ? std::nullopt : movedPointer(before, value, pointer);
    if (now && numberAt(value, *now) == numberAt(before, pointer))
      moved.insert(expressionKey(path, *now), it.value());
    it = m_expressions.erase(it);
  }
  for (auto it = moved.cbegin(); it != moved.cend(); ++it)
    m_expressions.insert(it.key(), it.value());
  if (value.isUndefined())
    m_values.remove(path);
  else
    m_values.insert(path, value);
}

void ValueStore::removeWithin(const QString &prefix) {
  for (const QString &path : paths(prefix))
    m_values.remove(path);
  for (const QString &key : expressions(prefix).keys())
    m_expressions.remove(key);
}

void ValueStore::setExpression(const QString &key, const QString &text) {
  if (text.trimmed().isEmpty())
    m_expressions.remove(key);
  else
    m_expressions.insert(key, text.trimmed());
}

QMap<QString, QString> ValueStore::expressions(const QString &prefix) const {
  QMap<QString, QString> found;
  for (auto it = m_expressions.cbegin(); it != m_expressions.cend(); ++it) {
    if (ScopePath::isWithin(keyPath(it.key()), prefix))
      found.insert(it.key(), it.value());
  }
  return found;
}

void ValueStore::setNumber(const QString &key, double number) {
  const QString path = keyPath(key);
  m_values.insert(path, withNumberAt(m_values.value(path), keyPointer(key), number));
}

QString ValueStore::expressionKey(const QString &path, const QString &pointer) {
  return pointer.isEmpty() ? path : path + QLatin1Char('#') + pointer;
}

QJsonValue ValueStore::numberAt(const QJsonValue &value, const QString &pointer) {
  QJsonValue current = value;
  for (const QString &segment : pointer.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
    bool index = false;
    const int at = segment.toInt(&index);
    if (index && current.isArray())
      current = current.toArray().at(at);
    else if (current.isObject())
      current = current.toObject().value(segment);
    else
      return QJsonValue(QJsonValue::Undefined);
  }
  return current.isDouble() ? current : QJsonValue(QJsonValue::Undefined);
}

QJsonValue ValueStore::withNumberAt(const QJsonValue &value, const QString &pointer, double number) {
  const QStringList segments = pointer.split(QLatin1Char('/'), Qt::SkipEmptyParts);
  if (segments.isEmpty())
    return number;
  const QString first = segments.first();
  const QString rest = QStringList(segments.mid(1)).join(QLatin1Char('/'));
  bool index = false;
  const int at = first.toInt(&index);
  if (index) {
    QJsonArray array = value.toArray();
    while (array.size() <= at)
      array.append(0);
    array[at] = withNumberAt(array.at(at), rest, number);
    return array;
  }
  QJsonObject object = value.toObject();
  object.insert(first, withNumberAt(object.value(first), rest, number));
  return object;
}

std::optional<QString> ValueStore::movedPointer(const QJsonValue &before, const QJsonValue &after, const QString &pointer) {
  QJsonValue from = before;
  QJsonValue to = after;
  QStringList moved;
  for (const QString &segment : pointer.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
    if (from.isArray() && to.isArray()) {
      const QJsonArray old = from.toArray();
      const QJsonArray now = to.toArray();
      const int was = segment.toInt();
      int at = was;
      const int gone = int(old.size() - now.size());
      // Items removed in one place: those after them moved up
      if (gone > 0 && (old.at(was).isArray() || old.at(was).isObject())) {
        int first = 0;
        while (first < now.size() && old.at(first) == now.at(first))
          ++first;
        bool shifted = true;
        for (int i = first; i < now.size(); ++i)
          shifted = shifted && now.at(i) == old.at(i + gone);
        if (shifted && was >= first) {
          if (was < first + gone)
            return std::nullopt;
          at = was - gone;
        }
      }
      if (at >= now.size())
        return std::nullopt;
      from = old.at(was);
      to = now.at(at);
      moved << QString::number(at);
    } else if (from.isObject() && to.isObject()) {
      const QJsonObject old = from.toObject();
      const QJsonObject now = to.toObject();
      QString key = segment;
      if (!now.contains(key)) {
        // Renamed: the one new entry that is the same otherwise
        QStringList same;
        for (auto it = now.begin(); it != now.end(); ++it) {
          if (!old.contains(it.key()) && it.value() == old.value(segment) && (it.value().isObject() || it.value().isArray()))
            same << it.key();
        }
        if (same.size() != 1)
          return std::nullopt;
        key = same.first();
      }
      from = old.value(segment);
      to = now.value(key);
      moved << key;
    } else {
      return std::nullopt;
    }
  }
  return moved.join(QLatin1Char('/'));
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
  QMap<QString, QString> movedExpressions;
  for (auto it = m_expressions.begin(); it != m_expressions.end();) {
    if (ScopePath::isWithin(keyPath(it.key()), from)) {
      movedExpressions.insert(to + it.key().mid(from.size()), it.value());
      it = m_expressions.erase(it);
    } else {
      ++it;
    }
  }
  for (auto it = movedExpressions.cbegin(); it != movedExpressions.cend(); ++it)
    m_expressions.insert(it.key(), it.value());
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

QJsonObject ValueStore::expressionsToJson() const {
  QJsonObject obj;
  for (auto it = m_expressions.cbegin(); it != m_expressions.cend(); ++it)
    obj.insert(it.key(), it.value());
  return obj;
}

void ValueStore::setExpressionsFromJson(const QJsonObject &obj) {
  m_expressions.clear();
  for (auto it = obj.begin(); it != obj.end(); ++it) {
    if (!it.value().toString().trimmed().isEmpty())
      m_expressions.insert(it.key(), it.value().toString().trimmed());
  }
}
