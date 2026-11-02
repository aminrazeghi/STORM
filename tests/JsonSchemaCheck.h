#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QStringList>

// The part of JSON Schema (2020-12) that solvers.schema.json uses: type, enum,
// required, properties, additionalProperties, items, and $ref to #/$defs. Qt has no
// schema validator, and this is enough to hold solvers.json to its schema.
class JsonSchemaCheck {
public:
  explicit JsonSchemaCheck(const QJsonObject &schema) : m_root(schema) {}

  QStringList errors(const QJsonValue &value) {
    m_errors.clear();
    check(value, m_root, QStringLiteral("$"));
    return m_errors;
  }

private:
  static bool hasType(const QJsonValue &value, const QString &type) {
    if (type == QLatin1String("object"))
      return value.isObject();
    if (type == QLatin1String("array"))
      return value.isArray();
    if (type == QLatin1String("string"))
      return value.isString();
    if (type == QLatin1String("boolean"))
      return value.isBool();
    if (type == QLatin1String("number"))
      return value.isDouble();
    if (type == QLatin1String("integer"))
      return value.isDouble() && value.toDouble() == static_cast<qint64>(value.toDouble());
    return false;
  }

  QJsonObject resolve(const QJsonObject &schema) const {
    const QString ref = schema.value(QStringLiteral("$ref")).toString();
    if (!ref.startsWith(QLatin1String("#/$defs/")))
      return schema;
    return m_root.value(QStringLiteral("$defs")).toObject().value(ref.mid(8)).toObject();
  }

  void check(const QJsonValue &value, const QJsonObject &given, const QString &path) {
    if (given.contains(QStringLiteral("$ref")) && resolve(given).isEmpty()) {
      m_errors << path + QStringLiteral(": unresolved $ref ") + given.value(QStringLiteral("$ref")).toString();
      return;
    }
    const QJsonObject schema = resolve(given);

    if (schema.contains(QStringLiteral("type")) && !hasType(value, schema.value(QStringLiteral("type")).toString())) {
      m_errors << path + QStringLiteral(": not of type ") + schema.value(QStringLiteral("type")).toString();
      return;
    }
    if (schema.contains(QStringLiteral("enum")) && !schema.value(QStringLiteral("enum")).toArray().contains(value)) {
      m_errors << path + QStringLiteral(": not one of the allowed values");
      return;
    }
    if (value.isObject()) {
      const QJsonObject obj = value.toObject();
      for (const QJsonValue &key : schema.value(QStringLiteral("required")).toArray()) {
        if (!obj.contains(key.toString()))
          m_errors << path + QStringLiteral(": missing ") + key.toString();
      }
      const QJsonObject properties = schema.value(QStringLiteral("properties")).toObject();
      const QJsonValue additional = schema.value(QStringLiteral("additionalProperties"));
      for (auto it = obj.begin(); it != obj.end(); ++it) {
        const QString childPath = path + QLatin1Char('.') + it.key();
        if (properties.contains(it.key()))
          check(it.value(), properties.value(it.key()).toObject(), childPath);
        else if (additional.isBool() && !additional.toBool())
          m_errors << childPath + QStringLiteral(": not allowed");
        else if (additional.isObject())
          check(it.value(), additional.toObject(), childPath);
      }
    }
    if (value.isArray() && schema.contains(QStringLiteral("items"))) {
      const QJsonArray array = value.toArray();
      for (int i = 0; i < array.size(); ++i)
        check(array[i], schema.value(QStringLiteral("items")).toObject(), path + QStringLiteral("[%1]").arg(i));
    }
  }

  QJsonObject m_root;
  QStringList m_errors;
};
