#include "JsonSchema.h"

#include <QJsonArray>
#include <QRegularExpression>

namespace {

bool hasType(const QJsonValue &value, const QString &type) {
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
  if (type == QLatin1String("null"))
    return value.isNull();
  return false;
}

bool hasAnyType(const QJsonValue &value, const QJsonValue &types) {
  if (types.isString())
    return hasType(value, types.toString());
  for (const QJsonValue &type : types.toArray()) {
    if (hasType(value, type.toString()))
      return true;
  }
  return false;
}

QString typeText(const QJsonValue &types) {
  if (types.isString())
    return types.toString();
  QStringList names;
  for (const QJsonValue &type : types.toArray())
    names << type.toString();
  return names.join(QLatin1String(" or "));
}

} // namespace

JsonSchema::JsonSchema(QJsonObject root, QMap<QString, QJsonObject> others)
    : m_root(std::move(root)), m_others(std::move(others)) {}

QStringList JsonSchema::errors(const QJsonValue &value) const {
  QStringList found;
  check(value, m_root, {}, QStringLiteral("$"), found);
  return found;
}

JsonSchema::Resolved JsonSchema::resolve(const QJsonObject &schema, const QString &file) const {
  const QString ref = schema.value(QStringLiteral("$ref")).toString();
  if (ref.isEmpty())
    return {schema, file};
  const int hash = ref.indexOf(QLatin1Char('#'));
  const QString refFile = hash > 0 ? ref.left(hash) : file;
  const QString pointer = hash >= 0 ? ref.mid(hash + 1) : QString();
  const QJsonObject document = refFile.isEmpty() ? m_root : m_others.value(refFile);
  if (document.isEmpty() || !pointer.startsWith(QLatin1String("/$defs/")))
    return {};
  const QJsonObject target = document.value(QStringLiteral("$defs")).toObject().value(pointer.mid(7)).toObject();
  if (target.isEmpty())
    return {};
  // A definition may itself be a reference
  return resolve(target, refFile);
}

void JsonSchema::check(const QJsonValue &value, const QJsonObject &given, const QString &givenFile, const QString &path,
                       QStringList &errors) const {
  const Resolved resolved = resolve(given, givenFile);
  if (given.contains(QStringLiteral("$ref")) && resolved.schema.isEmpty()) {
    errors << path + QStringLiteral(": unresolved $ref ") + given.value(QStringLiteral("$ref")).toString();
    return;
  }
  const QJsonObject &schema = resolved.schema;
  const QString &file = resolved.file;

  if (schema.contains(QStringLiteral("type")) && !hasAnyType(value, schema.value(QStringLiteral("type")))) {
    errors << path + QStringLiteral(": not of type ") + typeText(schema.value(QStringLiteral("type")));
    return;
  }
  if (schema.contains(QStringLiteral("enum")) && !schema.value(QStringLiteral("enum")).toArray().contains(value)) {
    errors << path + QStringLiteral(": not one of the allowed values");
    return;
  }
  if (schema.contains(QStringLiteral("const")) && schema.value(QStringLiteral("const")) != value) {
    errors << path + QStringLiteral(": not the required value");
    return;
  }
  for (const char *keyword : {"oneOf", "anyOf"}) {
    const QJsonArray options = schema.value(QLatin1String(keyword)).toArray();
    if (options.isEmpty())
      continue;
    int matching = 0;
    QStringList firstErrors;
    for (const QJsonValue &option : options) {
      QStringList optionErrors;
      check(value, option.toObject(), file, path, optionErrors);
      if (optionErrors.isEmpty())
        ++matching;
      else if (firstErrors.isEmpty() || optionErrors.size() < firstErrors.size())
        firstErrors = optionErrors;
    }
    const bool oneOf = QLatin1String(keyword) == QLatin1String("oneOf");
    if (matching == 0)
      errors << path + QStringLiteral(": matches none of %1 (closest: %2)").arg(QLatin1String(keyword), firstErrors.join(QLatin1String("; ")));
    else if (oneOf && matching > 1)
      errors << path + QStringLiteral(": matches %1 of oneOf, not exactly one").arg(matching);
  }
  if (value.isDouble()) {
    if (schema.contains(QStringLiteral("minimum")) && value.toDouble() < schema.value(QStringLiteral("minimum")).toDouble())
      errors << path + QStringLiteral(": below the minimum");
    if (schema.contains(QStringLiteral("maximum")) && value.toDouble() > schema.value(QStringLiteral("maximum")).toDouble())
      errors << path + QStringLiteral(": above the maximum");
  }
  if (value.isString() && schema.contains(QStringLiteral("pattern"))) {
    const QRegularExpression pattern(schema.value(QStringLiteral("pattern")).toString());
    if (!pattern.match(value.toString()).hasMatch())
      errors << path + QStringLiteral(": does not match ") + pattern.pattern();
  }
  if (value.isObject()) {
    const QJsonObject obj = value.toObject();
    for (const QJsonValue &key : schema.value(QStringLiteral("required")).toArray()) {
      if (!obj.contains(key.toString()))
        errors << path + QStringLiteral(": missing ") + key.toString();
    }
    const QJsonObject properties = schema.value(QStringLiteral("properties")).toObject();
    const QJsonValue additional = schema.value(QStringLiteral("additionalProperties"));
    for (auto it = obj.begin(); it != obj.end(); ++it) {
      // Notes, such as "_todo": "verify"
      if (it.key().startsWith(QLatin1Char('_')))
        continue;
      const QString childPath = path + QLatin1Char('.') + it.key();
      if (properties.contains(it.key()))
        check(it.value(), properties.value(it.key()).toObject(), file, childPath, errors);
      else if (additional.isBool() && !additional.toBool())
        errors << childPath + QStringLiteral(": not allowed");
      else if (additional.isObject())
        check(it.value(), additional.toObject(), file, childPath, errors);
    }
  }
  if (value.isArray()) {
    const QJsonArray array = value.toArray();
    if (schema.contains(QStringLiteral("minItems")) && array.size() < schema.value(QStringLiteral("minItems")).toInt())
      errors << path + QStringLiteral(": fewer than %1 items").arg(schema.value(QStringLiteral("minItems")).toInt());
    if (schema.contains(QStringLiteral("maxItems")) && array.size() > schema.value(QStringLiteral("maxItems")).toInt())
      errors << path + QStringLiteral(": more than %1 items").arg(schema.value(QStringLiteral("maxItems")).toInt());
    if (schema.contains(QStringLiteral("items"))) {
      for (int i = 0; i < array.size(); ++i)
        check(array[i], schema.value(QStringLiteral("items")).toObject(), file, path + QStringLiteral("[%1]").arg(i), errors);
    }
  }
}
