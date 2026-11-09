#ifndef VALUESTORE_H
#define VALUESTORE_H

#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <QString>
#include <QStringList>

/**
 * ValueStore — every setting of a case, by its scope path (ScopePath.h). It holds what
 * the user set, whether or not the current solver uses it: a value the solver has no
 * place for is dormant, ignored by generation and hidden from the UI, and applies again
 * once a solver that uses it is chosen. Which values apply is the interpreter's
 * question (EffectiveCase::applies), not this store's, so nothing here is ever marked.
 * Unset settings take their default from the catalogs.
 */
class ValueStore {
public:
  QJsonValue value(const QString &path) const { return m_values.value(path, QJsonValue(QJsonValue::Undefined)); }
  bool contains(const QString &path) const { return m_values.contains(path); }
  void set(const QString &path, const QJsonValue &value);
  void remove(const QString &path) { m_values.remove(path); }
  // Removes the path and everything below it
  void removeWithin(const QString &prefix);
  // Moves everything at or below from to the same place below to, as a rename does
  void renameWithin(const QString &from, const QString &to);
  // The paths at or below prefix, in order
  QStringList paths(const QString &prefix = {}) const;
  bool isEmpty() const { return m_values.isEmpty(); }

  QJsonObject toJson() const;
  static ValueStore fromJson(const QJsonObject &obj);

  bool operator==(const ValueStore &other) const { return m_values == other.m_values; }
  bool operator!=(const ValueStore &other) const { return !(*this == other); }

private:
  QMap<QString, QJsonValue> m_values;
};

#endif // !VALUESTORE_H
