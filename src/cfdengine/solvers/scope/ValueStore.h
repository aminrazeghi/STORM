#ifndef VALUESTORE_H
#define VALUESTORE_H

#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <QString>
#include <QStringList>

#include <optional>

/**
 * ValueStore — every setting of a case, by its scope path (ScopePath.h). It holds what
 * the user set, whether or not the current solver uses it: a value the solver has no
 * place for is dormant, ignored by generation and hidden from the UI, and applies again
 * once a solver that uses it is chosen. Which values apply is the interpreter's
 * question (EffectiveCase::applies), not this store's, so nothing here is ever marked.
 * Unset settings take their default from the catalogs.
 *
 * A number can be given by an expression of the case's parameters (Expression,
 * Parameters.h). The store then holds the expression beside the number it gives, which
 * everything else reads, by a key: the value's path, then "#" and where the number is
 * inside the value, "#0" for a vector's x, "#value/1" for a uniform field value's y; the
 * path alone for a number. Setting a value keeps the expressions whose numbers it leaves
 * as they were, so writing a vector whose y is an expression with a new x keeps y's.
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

  // The expression at a key, or empty
  QString expression(const QString &key) const { return m_expressions.value(key); }
  // Sets the expression at a key, empty to remove it; the number is Parameters' to set
  void setExpression(const QString &key, const QString &text);
  // The expressions whose paths are at or below prefix, by key
  QMap<QString, QString> expressions(const QString &prefix = {}) const;
  // Sets the number an expression gives, leaving the expression
  void setNumber(const QString &key, double number);

  static QString expressionKey(const QString &path, const QString &pointer = {});
  static QString keyPath(const QString &key) { return key.section(QLatin1Char('#'), 0, 0); }
  static QString keyPointer(const QString &key) { return key.section(QLatin1Char('#'), 1); }
  // The number at a pointer inside a value, or Undefined
  static QJsonValue numberAt(const QJsonValue &value, const QString &pointer);
  // The value with the number at a pointer replaced
  static QJsonValue withNumberAt(const QJsonValue &value, const QString &pointer, double number);
  // Where the number at a pointer in before is in after, when a list lost an item before it
  // or an item was renamed: nullopt when it is gone with its item
  static std::optional<QString> movedPointer(const QJsonValue &before, const QJsonValue &after, const QString &pointer);

  QJsonObject toJson() const;
  static ValueStore fromJson(const QJsonObject &obj);
  QJsonObject expressionsToJson() const;
  void setExpressionsFromJson(const QJsonObject &obj);

  bool operator==(const ValueStore &other) const { return m_values == other.m_values && m_expressions == other.m_expressions; }
  bool operator!=(const ValueStore &other) const { return !(*this == other); }

private:
  QMap<QString, QJsonValue> m_values;
  QMap<QString, QString> m_expressions;
};

#endif // !VALUESTORE_H
