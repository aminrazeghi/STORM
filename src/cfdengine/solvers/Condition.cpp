#include "Condition.h"

#include <QJsonArray>

namespace {

bool contains(const QJsonValue &expected, const QJsonValue &value) {
  if (expected.isArray())
    return expected.toArray().contains(value);
  return expected == value;
}

} // namespace

bool valueMatches(const QJsonValue &value, const QJsonValue &expected) {
  if (value.isUndefined())
    return false;
  if (expected.isObject() && expected.toObject().contains(QStringLiteral("not")))
    return !contains(expected.toObject().value(QStringLiteral("not")), value);
  return contains(expected, value);
}

bool conditionHolds(const QJsonObject &condition, const std::function<QJsonValue(const QString &key)> &lookup) {
  for (auto it = condition.begin(); it != condition.end(); ++it) {
    if (it.key().startsWith(QLatin1Char('_')))
      continue;
    if (!valueMatches(lookup(it.key()), it.value()))
      return false;
  }
  return true;
}
