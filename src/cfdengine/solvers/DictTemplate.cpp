#include "DictTemplate.h"

#include "ForkAdapter.h"

#include <QJsonArray>
#include <QStringList>

namespace DictTemplate {

QString fill(const QString &text, const Vars &vars) {
  if (!text.contains(QLatin1String("${")))
    return text;
  QString filled = text;
  for (auto it = vars.cbegin(); it != vars.cend(); ++it)
    filled.replace(QStringLiteral("${") + it.key() + QLatin1Char('}'), it.value());
  return filled;
}

QString foamValue(const QJsonValue &value) {
  if (value.isDouble())
    return foamNumber(value.toDouble());
  if (value.isBool())
    return value.toBool() ? QStringLiteral("yes") : QStringLiteral("no");
  if (value.isArray()) {
    QStringList parts;
    for (const QJsonValue &component : value.toArray())
      parts << foamValue(component);
    return QLatin1Char('(') + parts.join(QLatin1Char(' ')) + QLatin1Char(')');
  }
  if (value.isObject() && value.toObject().contains(QStringLiteral("value")))
    return foamValue(value.toObject().value(QStringLiteral("value")));
  return value.toString();
}

DictNode &nodeAt(DictNode &root, const QString &path) {
  DictNode *node = &root;
  for (const QString &segment : path.split(QLatin1Char('/'), Qt::SkipEmptyParts))
    node = &node->sub(segment);
  return *node;
}

void render(const QJsonObject &entries, const Vars &vars, DictNode &node, const IForkAdapter &adapter) {
  // JSON objects keep no order: type comes first, as OpenFOAM's files have it, and the
  // rest in alphabetical order
  QStringList keys = entries.keys();
  if (keys.removeOne(QStringLiteral("type")))
    keys.prepend(QStringLiteral("type"));
  for (const QString &rawKey : keys) {
    if (rawKey.startsWith(QLatin1Char('_')))
      continue;
    const QJsonValue raw = entries.value(rawKey);
    const QString key = fill(rawKey, vars);
    if (raw.isObject()) {
      render(raw.toObject(), vars, node.sub(key), adapter);
      continue;
    }
    // A list of dictionaries, each named by its _keyword: surfaces ( name { ... } );
    if (raw.isArray() && !raw.toArray().isEmpty() && raw.toArray().first().isObject()) {
      node.remove(key);
      for (const QJsonValue &item : raw.toArray()) {
        const QJsonObject object = item.toObject();
        // _each repeats the dictionary for each word of a list, "(U p)", as ${each}:
        // fieldAverage's fields ( U { mean on; } p { mean on; } )
        if (object.contains(QStringLiteral("_each"))) {
          QString words = fill(object.value(QStringLiteral("_each")).toString(), vars);
          words.remove(QLatin1Char('(')).remove(QLatin1Char(')'));
          for (const QString &word : words.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
            Vars eachVars = vars;
            eachVars.insert(QStringLiteral("each"), word);
            render(object, eachVars, node.listItem(key, fill(object.value(QStringLiteral("_keyword")).toString(), eachVars)), adapter);
          }
          continue;
        }
        render(object, vars, node.listItem(key, fill(object.value(QStringLiteral("_keyword")).toString(), vars)), adapter);
      }
      continue;
    }
    const QString value = raw.isString() ? fill(raw.toString(), vars) : foamValue(raw);
    if (key.startsWith(QLatin1Char('@'))) {
      // A key with a path, such as pointAndNormalDict/basePoint, goes in that dictionary
      for (const auto &[forkKey, forkValue] : adapter.keywordEntries(key.mid(1), value)) {
        const int slash = forkKey.lastIndexOf(QLatin1Char('/'));
        DictNode &target = slash < 0 ? node : nodeAt(node, forkKey.left(slash));
        target.set(forkKey.mid(slash + 1), forkValue);
      }
    } else {
      node.set(key, value);
    }
  }
}

bool isVarying(const QJsonValue &value) {
  if (!value.isObject())
    return false;
  const QString kind = value.toObject().value(QStringLiteral("kind")).toString();
  return !kind.isEmpty() && kind != QLatin1String("uniform");
}

QJsonValue uniformValue(const QJsonValue &value) {
  if (value.isObject() && value.toObject().value(QStringLiteral("kind")).toString() == QLatin1String("uniform"))
    return value.toObject().value(QStringLiteral("value"));
  return value;
}

QString fieldValueText(const QJsonValue &value) { return QStringLiteral("uniform ") + foamValue(uniformValue(value)); }

QString function1Text(const QJsonValue &value, QString *error) {
  if (!isVarying(value))
    return foamValue(uniformValue(value));
  const QJsonObject obj = value.toObject();
  const QString kind = obj.value(QStringLiteral("kind")).toString();
  if (kind == QLatin1String("table")) {
    QStringList points;
    for (const QJsonValue &point : obj.value(QStringLiteral("points")).toArray()) {
      const QJsonArray pair = point.toArray();
      points << QStringLiteral("(%1 %2)").arg(foamValue(pair.at(0)), foamValue(pair.at(1)));
    }
    return QStringLiteral("table (%1)").arg(points.join(QLatin1Char(' ')));
  }
  // TODO(verify): csvFile (with its coeffs) and expression Function1s, which differ
  // between forks; not written until checked against each
  if (error)
    *error = QStringLiteral("a %1 value in time").arg(kind);
  return {};
}

QList<Issue> renderBoundaryCondition(const EffectiveBc &bc, const QJsonObject &bcType, const IForkAdapter &adapter,
                                     DictNode &entry) {
  const QJsonArray parameters = bcType.value(QStringLiteral("parameters")).toArray();
  bool varying = false;
  for (const QJsonValue &param : parameters)
    varying = varying || isVarying(bc.params.value(param.toObject().value(QStringLiteral("key")).toString()));
  const QJsonObject templates = bcType.value(QStringLiteral("render")).toObject();
  if (varying && !templates.contains(QStringLiteral("varying")))
    return {Issue::error(QStringLiteral("%1 cannot vary in time.").arg(bc.type))};

  Vars vars;
  for (const QJsonValue &paramValue : parameters) {
    const QJsonObject param = paramValue.toObject();
    const QString key = param.value(QStringLiteral("key")).toString();
    const QString type = param.value(QStringLiteral("type")).toString();
    const QJsonValue value = bc.params.value(key);
    if (type == QLatin1String("fieldValue") || type == QLatin1String("function1")) {
      QString error;
      // A field value that varies in time is written as its condition's Function1
      const bool asFunction = type == QLatin1String("function1") || isVarying(value);
      vars.insert(key, asFunction ? function1Text(value, &error) : fieldValueText(value));
      if (!error.isEmpty())
        return {Issue::notImplemented(QStringLiteral("%1 for %2").arg(error, bc.type))};
    } else {
      vars.insert(key, foamValue(value));
    }
  }
  render(templates.value(varying ? QStringLiteral("varying") : QStringLiteral("uniform")).toObject(), vars, entry, adapter);
  if (entry.contains(QStringLiteral("type")))
    entry.set(QStringLiteral("type"), adapter.bcName(entry.value(QStringLiteral("type"))));
  return {};
}

} // namespace DictTemplate
