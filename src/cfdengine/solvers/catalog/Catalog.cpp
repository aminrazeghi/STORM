#include "Catalog.h"

#include "../JsonSchema.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

namespace {

const QString kDirectory = QStringLiteral(":/storm/solvers/catalog/");
const QStringList kData = {QStringLiteral("modules"), QStringLiteral("fields"), QStringLiteral("bcTypes"),
                           QStringLiteral("bcPresets"), QStringLiteral("addons"), QStringLiteral("materials"),
                           QStringLiteral("numerics"), QStringLiteral("fluids"), QStringLiteral("solids")};

// A database fluid as each kind it has the properties for: an incompressible fluid
// (nu = mu / rho, rho, its rheology), and a fluid with heat transfer (Pr = mu Cp / kappa
// unless given, rho0 = rho, T0 = T); "as" gives a kind's values as they are
QVector<QJsonObject> fluidMaterials(const QJsonObject &fluid) {
  const auto number = [&](const char *key) { return fluid.value(QLatin1String(key)).toDouble(); };
  const auto has = [&](const char *key) { return fluid.value(QLatin1String(key)).isDouble(); };
  const QJsonObject as = fluid.value(QStringLiteral("as")).toObject();
  QVector<QJsonObject> materials;
  const auto add = [&](const QString &kind, QJsonObject properties) {
    const QJsonObject given = as.value(kind).toObject();
    for (auto it = given.begin(); it != given.end(); ++it)
      properties.insert(it.key(), it.value());
    QJsonObject material = {{QStringLiteral("name"), fluid.value(QStringLiteral("name"))},
                            {QStringLiteral("kind"), kind},
                            {QStringLiteral("properties"), properties}};
    for (const char *key : {"category", "T", "colour", "note", "source"}) {
      if (fluid.contains(QLatin1String(key)))
        material.insert(QLatin1String(key), fluid.value(QLatin1String(key)));
    }
    materials << material;
  };
  QJsonObject incompressible = {{QStringLiteral("nu"), number("mu") / number("rho")}, {QStringLiteral("rho"), number("rho")}};
  const QJsonObject rheology = fluid.value(QStringLiteral("rheology")).toObject();
  for (auto it = rheology.begin(); it != rheology.end(); ++it)
    incompressible.insert(it.key(), it.value());
  add(QStringLiteral("incompressibleFluid"), incompressible);
  if (has("molWeight") && has("Cp") && (has("Pr") || has("kappa")) && has("beta"))
    add(QStringLiteral("thermoFluid"),
        {{QStringLiteral("molWeight"), number("molWeight")},
         {QStringLiteral("Cp"), number("Cp")},
         {QStringLiteral("mu"), number("mu")},
         {QStringLiteral("Pr"), has("Pr") ? number("Pr") : number("mu") * number("Cp") / number("kappa")},
         {QStringLiteral("Hf"), 0},
         {QStringLiteral("rho0"), number("rho")},
         {QStringLiteral("T0"), number("T")},
         {QStringLiteral("beta"), number("beta")}});
  return materials;
}

QJsonObject solidMaterial(const QJsonObject &solid) {
  QJsonObject material = {{QStringLiteral("name"), solid.value(QStringLiteral("name"))},
                          {QStringLiteral("kind"), QStringLiteral("solid")},
                          {QStringLiteral("properties"), QJsonObject{{QStringLiteral("rho"), solid.value(QStringLiteral("rho"))},
                                                                     {QStringLiteral("Cp"), solid.value(QStringLiteral("Cp"))},
                                                                     {QStringLiteral("kappa"), solid.value(QStringLiteral("kappa"))}}}};
  for (const char *key : {"category", "colour", "note", "source"}) {
    if (solid.contains(QLatin1String(key)))
      material.insert(QLatin1String(key), solid.value(QLatin1String(key)));
  }
  return material;
}

void collectTodos(const QJsonValue &value, const QString &file, const QString &path, QStringList &todos) {
  if (value.isObject()) {
    const QJsonObject obj = value.toObject();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
      if (it.key() == QLatin1String("_todo"))
        todos << QStringLiteral("%1: %2: %3").arg(file, path, it.value().toString());
      else
        collectTodos(it.value(), file, path + QLatin1Char('.') + it.key(), todos);
    }
  } else if (value.isArray()) {
    const QJsonArray array = value.toArray();
    for (int i = 0; i < array.size(); ++i)
      collectTodos(array[i], file, path + QStringLiteral("[%1]").arg(i), todos);
  }
}

QStringList strings(const QJsonValue &value) {
  QStringList list;
  for (const QJsonValue &entry : value.toArray())
    list << entry.toString();
  return list;
}

// The fields an option's enum values add
QStringList enumFields(const QJsonObject &option) {
  QStringList fields;
  for (const QJsonValue &value : option.value(QStringLiteral("enum")).toArray())
    fields += strings(value.toObject().value(QStringLiteral("fields")));
  return fields;
}

// A role's default condition: a name, or the first of a list of conditional ones
QStringList defaultBcs(const QJsonValue &value) {
  if (value.isString())
    return {value.toString()};
  QStringList bcs;
  for (const QJsonValue &choice : value.toArray())
    bcs << choice.toObject().value(QStringLiteral("bc")).toString();
  return bcs;
}

} // namespace

Catalog::Catalog() { load({}); }

Catalog::Catalog(const QMap<QString, QByteArray> &replacements) { load(replacements); }

const Catalog &Catalog::bundled() {
  static const Catalog kCatalog;
  return kCatalog;
}

QStringList Catalog::fileNames() {
  QStringList names = {QStringLiteral("common.schema.json"), QStringLiteral("selectors.schema.json")};
  for (const QString &name : kData)
    names << name + QStringLiteral(".json") << name + QStringLiteral(".schema.json");
  return names;
}

void Catalog::load(const QMap<QString, QByteArray> &replacements) {
  QMap<QString, QJsonObject> documents;
  for (const QString &name : fileNames()) {
    QByteArray bytes = replacements.value(name);
    if (!replacements.contains(name)) {
      QFile file(kDirectory + name);
      if (!file.open(QIODevice::ReadOnly)) {
        m_errors << QStringLiteral("%1: cannot be read").arg(name);
        continue;
      }
      bytes = file.readAll();
    }
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
      m_errors << QStringLiteral("%1: not a JSON object: %2").arg(name, error.errorString());
      continue;
    }
    documents.insert(name, document.object());
    if (name.endsWith(QLatin1String(".schema.json")))
      m_schemas.insert(name, document.object());
  }

  for (const QString &name : kData) {
    const QString dataFile = name + QStringLiteral(".json");
    const QString schemaFile = name + QStringLiteral(".schema.json");
    if (!documents.contains(dataFile) || !documents.contains(schemaFile))
      continue;
    const JsonSchema schema(m_schemas.value(schemaFile), m_schemas);
    for (const QString &error : schema.errors(documents.value(dataFile)))
      m_errors << dataFile + QStringLiteral(": ") + error;
    collectTodos(documents.value(dataFile), dataFile, QStringLiteral("$"), m_todos);
  }

  const QJsonObject modules = documents.value(QStringLiteral("modules.json"));
  m_modules = modules.value(QStringLiteral("modules")).toObject();
  m_pairOptions = modules.value(QStringLiteral("pairOptions")).toObject();
  m_steps = modules.value(QStringLiteral("steps")).toObject();
  m_itemSchemas = modules.value(QStringLiteral("itemSchemas")).toObject();
  m_fields = documents.value(QStringLiteral("fields.json")).value(QStringLiteral("fields")).toObject();
  m_bcTypes = documents.value(QStringLiteral("bcTypes.json")).value(QStringLiteral("bcTypes")).toObject();
  m_presets = documents.value(QStringLiteral("bcPresets.json")).value(QStringLiteral("presets")).toObject();
  m_addons = documents.value(QStringLiteral("addons.json")).value(QStringLiteral("addons")).toObject();
  m_numerics = documents.value(QStringLiteral("numerics.json"));
  const QJsonObject materials = documents.value(QStringLiteral("materials.json"));
  m_materialKinds = materials.value(QStringLiteral("kinds")).toObject();
  // The starter materials: the database's, as each kind
  for (const QJsonValue &fluid : documents.value(QStringLiteral("fluids.json")).value(QStringLiteral("fluids")).toArray())
    m_materials += fluidMaterials(fluid.toObject());
  for (const QJsonValue &solid : documents.value(QStringLiteral("solids.json")).value(QStringLiteral("solids")).toArray())
    m_materials << solidMaterial(solid.toObject());
  crossCheck();
}

void Catalog::crossCheck() {
  const auto checkField = [&](const QString &where, const QString &id) {
    if (!m_fields.contains(id))
      m_errors << QStringLiteral("%1: unknown field \"%2\"").arg(where, id);
  };
  for (auto it = m_modules.begin(); it != m_modules.end(); ++it) {
    const QJsonObject module = it.value().toObject();
    const QString where = QStringLiteral("modules.json: %1").arg(it.key());
    QStringList fields = strings(module.value(QStringLiteral("fields")));
    for (const QJsonValue &option : module.value(QStringLiteral("options")).toArray())
      fields += enumFields(option.toObject());
    for (const QJsonValue &conditional : module.value(QStringLiteral("conditionalFields")).toArray())
      fields += strings(conditional.toObject().value(QStringLiteral("fields")));
    const QJsonObject replaces = module.value(QStringLiteral("replacesFields")).toObject();
    for (auto replaced = replaces.begin(); replaced != replaces.end(); ++replaced)
      fields << replaced.key() << replaced.value().toString();
    for (const QString &field : fields)
      checkField(where, field);
  }

  for (auto it = m_fields.begin(); it != m_fields.end(); ++it) {
    const QJsonObject field = it.value().toObject();
    const QString name = field.value(QStringLiteral("name")).toString();
    const QString kind = field.value(QStringLiteral("kind")).toString();
    const QJsonObject byRole = field.value(QStringLiteral("bcByRole")).toObject();
    for (auto role = byRole.begin(); role != byRole.end(); ++role) {
      const QString where = QStringLiteral("fields.json: %1.bcByRole.%2").arg(it.key(), role.key());
      const QJsonObject choices = role.value().toObject();
      const QStringList allowed = strings(choices.value(QStringLiteral("allowed")));
      for (const QString &bc : allowed) {
        const QJsonObject type = bcType(bc);
        if (type.isEmpty()) {
          m_errors << QStringLiteral("%1: unknown condition \"%2\"").arg(where, bc);
          continue;
        }
        if (!strings(type.value(QStringLiteral("fieldKinds"))).contains(kind))
          m_errors << QStringLiteral("%1: %2 is not for %3 fields").arg(where, bc, kind);
        const QStringList roles = strings(type.value(QStringLiteral("roles")));
        if (!roles.isEmpty() && !roles.contains(role.key()))
          m_errors << QStringLiteral("%1: %2 is not for a patch that is an %3").arg(where, bc, role.key());
        const QStringList forFields = strings(type.value(QStringLiteral("fields")));
        if (!forFields.isEmpty() && !name.contains(QLatin1Char('$')) && !forFields.contains(name))
          m_errors << QStringLiteral("%1: %2 is not for %3").arg(where, bc, name);
      }
      for (const QString &bc : defaultBcs(choices.value(QStringLiteral("default")))) {
        if (!allowed.contains(bc))
          m_errors << QStringLiteral("%1: the default %2 is not allowed").arg(where, bc);
      }
    }
  }

  for (auto it = m_presets.begin(); it != m_presets.end(); ++it) {
    const QJsonObject fields = it.value().toObject().value(QStringLiteral("fields")).toObject();
    for (auto field = fields.begin(); field != fields.end(); ++field) {
      const QJsonArray choices = field.value().isArray() ? field.value().toArray() : QJsonArray{field.value()};
      for (const QJsonValue &choice : choices) {
        const QString bc = choice.toObject().value(QStringLiteral("bc")).toString();
        if (bc != QLatin1String("@roleDefault") && !m_bcTypes.contains(bc))
          m_errors << QStringLiteral("bcPresets.json: %1.%2: unknown condition \"%3\"").arg(it.key(), field.key(), bc);
      }
    }
  }

  for (auto it = m_addons.begin(); it != m_addons.end(); ++it) {
    const QJsonObject addon = it.value().toObject();
    const QString where = QStringLiteral("addons.json: %1").arg(it.key());
    for (const QString &field : strings(addon.value(QStringLiteral("addsFields"))))
      checkField(where, field);
    for (const QString &module : strings(addon.value(QStringLiteral("appliesTo")).toObject().value(QStringLiteral("modules")))) {
      if (!m_modules.contains(module))
        m_errors << QStringLiteral("%1: unknown module \"%2\"").arg(where, module);
    }
  }

  QSet<QString> materialNames;
  for (const QJsonObject &material : m_materials) {
    const QString name = material.value(QStringLiteral("name")).toString();
    const QString kind = material.value(QStringLiteral("kind")).toString();
    const QString where = QStringLiteral("%1: %2 (%3)").arg(kind == QLatin1String("solid") ? QStringLiteral("solids.json") : QStringLiteral("fluids.json"), name, kind);
    if (materialNames.contains(kind + QLatin1Char('/') + name))
      m_errors << where + QStringLiteral(": named twice");
    materialNames.insert(kind + QLatin1Char('/') + name);
    if (!m_materialKinds.contains(kind)) {
      m_errors << where + QStringLiteral(": unknown kind");
      continue;
    }
    QStringList keys;
    QStringList required;
    for (const QJsonValue &property : materialKind(kind).value(QStringLiteral("properties")).toArray()) {
      keys << property.toObject().value(QStringLiteral("key")).toString();
      if (!property.toObject().value(QStringLiteral("optional")).toBool())
        required << keys.last();
    }
    const QJsonObject properties = material.value(QStringLiteral("properties")).toObject();
    for (const QString &key : required) {
      if (!properties.contains(key))
        m_errors << where + QStringLiteral(": no ") + key;
    }
    for (auto property = properties.begin(); property != properties.end(); ++property) {
      if (!keys.contains(property.key()))
        m_errors << where + QStringLiteral(": unknown property ") + property.key();
    }
  }
}

QString Catalog::fieldIdByName(const QString &name) const {
  // A field's id first: two fields may share a name (alpha and alpha_multiphase)
  if (m_fields.contains(name))
    return name;
  for (auto it = m_fields.begin(); it != m_fields.end(); ++it) {
    if (it.value().toObject().value(QStringLiteral("name")).toString() == name)
      return it.key();
  }
  return {};
}

QJsonObject Catalog::material(const QString &name, const QString &kind) const {
  for (const QJsonObject &material : m_materials) {
    if (material.value(QStringLiteral("name")).toString() == name && material.value(QStringLiteral("kind")).toString() == kind)
      return material;
  }
  return {};
}

QStringList Catalog::materialNames(const QString &kind) const {
  QStringList names;
  for (const QJsonObject &material : m_materials) {
    if (material.value(QStringLiteral("kind")).toString() == kind)
      names << material.value(QStringLiteral("name")).toString();
  }
  return names;
}

QStringList Catalog::selectorErrors(const QJsonValue &selector) const {
  return JsonSchema(m_schemas.value(QStringLiteral("selectors.schema.json")), m_schemas).errors(selector);
}
