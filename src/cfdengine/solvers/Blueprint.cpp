#include "Blueprint.h"

namespace {

QStringList strings(const QJsonValue &value) {
  QStringList list;
  for (const QJsonValue &entry : value.toArray())
    list << entry.toString();
  return list;
}

// A count of solvers.json: an integer, or null for no limit
int count(const QJsonValue &value, int fallback) {
  if (value.isNull())
    return Blueprint::kUnlimited;
  return value.isDouble() ? value.toInt() : fallback;
}

} // namespace

const Blueprint::RegionSpec *Blueprint::region(const QString &type) const {
  for (const RegionSpec &spec : regions) {
    if (spec.type == type)
      return &spec;
  }
  return nullptr;
}

const Blueprint::CollectionSpec *Blueprint::collection(const QString &name) const {
  for (const CollectionSpec &spec : collections) {
    if (spec.name == name)
      return &spec;
  }
  return nullptr;
}

QStringList Blueprint::allModules() const {
  QStringList modules;
  for (const RegionSpec &spec : regions) {
    for (const QString &module : spec.modules) {
      if (!modules.contains(module))
        modules << module;
    }
  }
  return modules;
}

Blueprint Blueprint::fromJson(const QJsonObject &obj) {
  Blueprint blueprint;
  for (const QJsonValue &value : obj.value(QStringLiteral("regions")).toArray()) {
    const QJsonObject region = value.toObject();
    RegionSpec spec;
    spec.type = region.value(QStringLiteral("type")).toString();
    spec.min = count(region.value(QStringLiteral("min")), 1);
    spec.max = count(region.value(QStringLiteral("max")), 1);
    spec.modules = strings(region.value(QStringLiteral("modules")));
    spec.materialKind = region.value(QStringLiteral("materialKind")).toString();
    blueprint.regions << spec;
  }
  blueprint.regionSource = obj.value(QStringLiteral("regionSource")).toString(blueprint.regionSource);

  const QJsonObject collections = obj.value(QStringLiteral("collections")).toObject();
  for (auto it = collections.begin(); it != collections.end(); ++it) {
    const QJsonObject collection = it.value().toObject();
    CollectionSpec spec;
    spec.name = it.key();
    spec.scope = collection.value(QStringLiteral("scope")).toString(spec.scope);
    spec.regionType = collection.value(QStringLiteral("regionType")).toString();
    spec.min = count(collection.value(QStringLiteral("min")), 0);
    spec.max = count(collection.value(QStringLiteral("max")), kUnlimited);
    spec.materialKind = collection.value(QStringLiteral("materialKind")).toString();
    spec.fieldTemplates = collection.value(QStringLiteral("fieldTemplates")).toArray();
    spec.fieldsFor = collection.value(QStringLiteral("fieldsFor")).toString(spec.fieldsFor);
    spec.pairOptions = strings(collection.value(QStringLiteral("pairOptions")));
    spec.itemSchemaRef = collection.value(QStringLiteral("itemSchemaRef")).toString();
    spec.itemParams = collection.value(QStringLiteral("itemParams")).toArray();
    blueprint.collections << spec;
  }

  const QJsonObject interfaces = obj.value(QStringLiteral("interfaces")).toObject();
  for (const QJsonValue &pair : interfaces.value(QStringLiteral("between")).toArray()) {
    const QStringList types = strings(pair);
    if (types.size() == 2)
      blueprint.interfacePairs.append({types[0], types[1]});
  }
  const QJsonObject bcs = interfaces.value(QStringLiteral("bc")).toObject();
  for (auto it = bcs.begin(); it != bcs.end(); ++it)
    blueprint.interfaceBcs.insert(it.key(), it.value().toString());

  const QJsonObject initialization = obj.value(QStringLiteral("initialization")).toObject();
  blueprint.initializationFields = strings(initialization.value(QStringLiteral("allowedFields")));
  blueprint.initializationTool = initialization.value(QStringLiteral("tool")).toString(blueprint.initializationTool);
  blueprint.layout = obj.value(QStringLiteral("layout")).toString(blueprint.layout);

  for (const QJsonValue &value : obj.value(QStringLiteral("steps")).toArray()) {
    StepSpec step;
    if (value.isString()) {
      step.id = value.toString();
    } else {
      const QJsonObject stepObj = value.toObject();
      step.id = stepObj.value(QStringLiteral("id")).toString();
      step.stage = stepObj.value(QStringLiteral("stage")).toString();
      step.command = stepObj.value(QStringLiteral("command")).toString();
      step.arguments = strings(stepObj.value(QStringLiteral("args")));
      step.perRegion = stepObj.value(QStringLiteral("perRegion")).toBool();
      step.inputs = strings(stepObj.value(QStringLiteral("inputs")));
    }
    blueprint.steps << step;
  }
  return blueprint;
}

QJsonObject mergePatch(const QJsonObject &target, const QJsonObject &patch) {
  QJsonObject merged = target;
  for (auto it = patch.begin(); it != patch.end(); ++it) {
    if (it.value().isNull())
      merged.remove(it.key());
    else if (it.value().isObject() && merged.value(it.key()).isObject())
      merged[it.key()] = mergePatch(merged.value(it.key()).toObject(), it.value().toObject());
    else
      merged[it.key()] = it.value();
  }
  return merged;
}
