#ifndef CONDITION_H
#define CONDITION_H

#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include <functional>

/**
 * Whether every key of a catalog condition ("when", "visibleIf", "requires") holds.
 * lookup gives the value a key names, or an undefined QJsonValue if it names nothing,
 * which fails any condition. Each expected value is a value it must equal, a list of
 * values it may be, or {"not": value or list}.
 */
bool conditionHolds(const QJsonObject &condition, const std::function<QJsonValue(const QString &key)> &lookup);

/** Whether a value is one of what a condition expects, as conditionHolds checks it. */
bool valueMatches(const QJsonValue &value, const QJsonValue &expected);

#endif // !CONDITION_H
