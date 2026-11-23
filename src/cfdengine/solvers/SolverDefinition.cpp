#include "SolverDefinition.h"

#include <QJsonArray>

namespace {

QStringList strings(const QJsonValue &value) {
  QStringList list;
  if (value.isString())
    return {value.toString()};
  for (const QJsonValue &entry : value.toArray())
    list << entry.toString();
  return list;
}

QMap<QString, QStringList> stringLists(const QJsonObject &obj) {
  QMap<QString, QStringList> map;
  for (auto it = obj.begin(); it != obj.end(); ++it)
    map.insert(it.key(), strings(it.value()));
  return map;
}

} // namespace

SolverDefinition SolverDefinition::fromJson(const QJsonObject &obj, const QJsonObject &blueprints) {
  SolverDefinition definition;
  definition.id = obj.value(QStringLiteral("id")).toString();
  definition.displayName = obj.value(QStringLiteral("displayName")).toString();
  definition.family = obj.value(QStringLiteral("family")).toString();
  definition.algorithm = obj.value(QStringLiteral("algorithm")).toString();
  definition.blueprintRef = obj.value(QStringLiteral("blueprintRef")).toString();
  definition.blueprintJson = definition.blueprintRef.isEmpty()
                                 ? obj.value(QStringLiteral("blueprint")).toObject()
                                 : mergePatch(blueprints.value(definition.blueprintRef).toObject(),
                                              obj.value(QStringLiteral("overrides")).toObject());
  definition.blueprint = Blueprint::fromJson(definition.blueprintJson);
  definition.tags = stringLists(obj.value(QStringLiteral("tags")).toObject());
  definition.limited = stringLists(obj.value(QStringLiteral("limited")).toObject());
  const QJsonObject executables = obj.value(QStringLiteral("executable")).toObject();
  for (auto it = executables.begin(); it != executables.end(); ++it) {
    const QJsonObject executable = it.value().toObject();
    definition.executables.insert(it.key(), {executable.value(QStringLiteral("cmd")).toString(),
                                             strings(executable.value(QStringLiteral("args")))});
  }
  definition.role = obj.value(QStringLiteral("role")).toString(definition.role);
  definition.tier = obj.value(QStringLiteral("tier")).toInt(definition.tier);
  definition.hidden = obj.value(QStringLiteral("hidden")).toBool(false);
  definition.timeStep = obj.value(QStringLiteral("timeStep")).toString();
  return definition;
}
