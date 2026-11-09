#ifndef JSONSCHEMA_H
#define JSONSCHEMA_H

#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <QStringList>

/**
 * JsonSchema — the part of JSON Schema (2020-12) that Ryujin's own schemas use, as Qt
 * has no validator: type (a name or a list of names, "null" included), enum, const,
 * required, properties, additionalProperties, items, minItems, maxItems, minimum,
 * maximum, pattern, oneOf, anyOf, and $ref to "#/$defs/x" or to "<file>#/$defs/x" of
 * another schema it was given.
 *
 * Keys starting with an underscore, such as "_todo" and "_comment", are notes and are
 * never checked, wherever they are.
 */
class JsonSchema {
public:
  // others: further schemas by file name, for cross-file references
  explicit JsonSchema(QJsonObject root, QMap<QString, QJsonObject> others = {});

  // Every way the value breaks the schema, as "$.path: problem"; empty if it holds
  QStringList errors(const QJsonValue &value) const;

private:
  struct Resolved {
    QJsonObject schema;
    // The file the schema came from: "" for the root
    QString file;
  };
  Resolved resolve(const QJsonObject &schema, const QString &file) const;
  void check(const QJsonValue &value, const QJsonObject &schema, const QString &file, const QString &path,
             QStringList &errors) const;

  QJsonObject m_root;
  QMap<QString, QJsonObject> m_others;
};

#endif // !JSONSCHEMA_H
