#include "BlueprintInterpreter.h"

#include "Selector.h"

#include "Condition.h"
#include "DictBuilder.h"
#include "ForkAdapter.h"
#include "SolverDefinition.h"
#include "catalog/Catalog.h"
#include "scope/Parameters.h"
#include "scope/ScopePath.h"

#include <QHash>
#include <QJsonArray>
#include <QRegularExpression>

#include <cmath>

namespace {

const QStringList kRoles = {QStringLiteral("inlet"), QStringLiteral("outlet"), QStringLiteral("opening"), QStringLiteral("wall")};
const QStringList kConstraintRoles = {QStringLiteral("empty"), QStringLiteral("symmetry"), QStringLiteral("symmetryPlane"),
                                      QStringLiteral("wedge"), QStringLiteral("cyclic")};
const QString kInterface = QStringLiteral("interface");
const QString kInitialization = QStringLiteral("initialization");
const QString kAddonPrefix = QStringLiteral("addons.");

QStringList strings(const QJsonValue &value) {
  QStringList list;
  for (const QJsonValue &entry : value.toArray())
    list << entry.toString();
  return list;
}

// "alpha.${phase}" for the item water → "alpha.water"
QString fillTemplate(const QString &text, const QString &item) {
  static const QRegularExpression kPlaceholder(QStringLiteral(R"(\$\{[^}]*\})"));
  QString filled = text;
  return filled.replace(kPlaceholder, item);
}

// The names a template stands for: "alpha.${phase}" → ^alpha\.(.+)$
QRegularExpression templatePattern(const QString &text) {
  static const QRegularExpression kPlaceholder(QStringLiteral(R"(\$\{[^}]*\})"));
  QStringList parts;
  for (const QString &part : text.split(kPlaceholder))
    parts << QRegularExpression::escape(part);
  return QRegularExpression(QLatin1Char('^') + parts.join(QStringLiteral("(.+)")) + QLatin1Char('$'));
}

QString enumValue(const QJsonValue &entry) {
  return entry.isString() ? entry.toString() : entry.toObject().value(QStringLiteral("value")).toString();
}

QJsonObject enumEntry(const QJsonArray &values, const QString &value) {
  for (const QJsonValue &entry : values) {
    if (enumValue(entry) == value)
      return entry.isObject() ? entry.toObject() : QJsonObject{{QStringLiteral("value"), value}};
  }
  return {};
}

// A parameter's default, with the placeholders of bcTypes.json filled in: ${default} is
// the field's value for the patch's role, ${internal} its internal value, ${materialRho}
// the density of the region's material, ${firstFraction} the first phase's fraction
// (alpha.water: interFoam's solved one)
QJsonValue resolveDefault(const QJsonValue &given, const QJsonValue &roleDefault, const QJsonValue &internal,
                          const QString &regionType, const QJsonObject &material, const QString &firstFraction = {}) {
  if (!given.isString())
    return given;
  const QString text = given.toString();
  if (text == QLatin1String("${default}"))
    return roleDefault.isUndefined() ? internal : roleDefault;
  if (text == QLatin1String("${internal}"))
    return internal;
  if (text == QLatin1String("${materialRho}"))
    return material.value(QStringLiteral("rho")).toDouble(1);
  QString filled = text;
  filled.replace(QStringLiteral("${firstFraction}"), firstFraction);
  return filled.replace(QStringLiteral("${regionType}"), regionType);
}

// A tag as people write it: rans → RANS
QString tagText(const QString &tag) {
  static const QHash<QString, QString> kTexts = {{QStringLiteral("rans"), QStringLiteral("RANS")},
                                                 {QStringLiteral("les"), QStringLiteral("LES")}};
  return kTexts.value(tag, tag);
}

QStringList tagTexts(const QJsonValue &wanted) {
  QStringList texts;
  for (const QString &tag : wanted.isArray() ? strings(wanted) : QStringList{wanted.toString()})
    texts << tagText(tag);
  return texts;
}

bool isEmptyValue(const QJsonValue &value) {
  return value.isNull() || value.isUndefined() || (value.isString() && value.toString().trimmed().isEmpty()) ||
         (value.isArray() && value.toArray().isEmpty());
}

QString countText(int count) { return count == Blueprint::kUnlimited ? QStringLiteral("any number") : QString::number(count); }

// One interpretation: the solver, the setup, and the result being built
class Run {
public:
  Run(const SolverDefinition &solver, const CaseSetup &setup, const Catalog &catalog, const IForkAdapter *adapter,
      EffectiveCase &result)
      : m_solver(solver), m_setup(setup), m_catalog(catalog), m_adapter(adapter), m_result(result) {}

  void interpret();

private:
  QJsonValue stored(const QString &path) const { return m_setup.values.value(path); }
  void use(const QString &path) { m_result.applicablePaths.insert(path); }
  void error(const QString &message, const QString &target = {}) { m_result.issues << Issue::error(message, target); }
  void warning(const QString &message, const QString &target = {}) { m_result.issues << Issue::warning(message, target); }

  QStringList supportedTags(const QString &facet) const;
  QJsonObject resolveMaterial(const QString &name, const QString &kind) const;
  // Settings from a parameter list: stored under prefix, or defaulted; each one used
  QJsonObject parameters(const QJsonArray &params, const QString &prefix);
  void defaultFieldsOfTheCase(const RegionScope &scope, EffectiveRegion &region);

  EffectiveRegion region(const RegionScope &scope, const Blueprint::RegionSpec &spec);
  void options(const RegionScope &scope, EffectiveRegion &region);
  void material(const RegionScope &scope, EffectiveRegion &region);
  void collections(const RegionScope &scope, EffectiveRegion &region);
  void addons(const RegionScope &scope, EffectiveRegion &region);
  void fields(EffectiveRegion &region);
  void initialization(const RegionScope &scope, EffectiveRegion &region);
  void valueChecks(const EffectiveRegion &region);
  void fractionChecks(const EffectiveRegion &region);
  void selectorChecks(const EffectiveRegion &region);
  void interfaces();
  void patches(const RegionScope *scope, EffectiveRegion &region);
  EffectiveBc condition(const EffectiveRegion &region, const EffectivePatch &patch, const EffectiveField &field);
  void checks(const EffectiveRegion &region);
  // Each addon's required settings, and the patches, fields, and monitors it names
  void addonChecks(const EffectiveRegion &region);

  const SolverDefinition &m_solver;
  const CaseSetup &m_setup;
  const Catalog &m_catalog;
  const IForkAdapter *m_adapter;
  EffectiveCase &m_result;
};

QStringList Run::supportedTags(const QString &facet) const {
  QStringList tags = m_solver.tags.value(facet);
  for (const QString &tag : m_solver.limited.value(facet)) {
    if (m_adapter && m_adapter->supports(m_solver.limitedFeature(facet, tag)))
      tags << tag;
  }
  return tags;
}

QJsonObject Run::resolveMaterial(const QString &name, const QString &kind) const {
  if (const Material *own = m_setup.material(name); own && own->kind == kind)
    return own->properties;
  return m_catalog.material(name, kind).value(QStringLiteral("properties")).toObject();
}

QJsonObject Run::parameters(const QJsonArray &params, const QString &prefix) {
  QJsonObject values;
  for (const QJsonValue &paramValue : params) {
    const QJsonObject param = paramValue.toObject();
    const QString key = param.value(QStringLiteral("key")).toString();
    const QString path = prefix + QLatin1Char('/') + key;
    use(path);
    const QJsonValue value = stored(path);
    QJsonValue effective = value.isUndefined() ? param.value(QStringLiteral("default")) : value;
    // A choice the solver cannot take (a phase's non-Newtonian viscosity on Foundation)
    // is its default, the stored value kept
    const QString facet = param.value(QStringLiteral("filterBySolverTag")).toString();
    if (!facet.isEmpty()) {
      const QStringList tags = supportedTags(facet);
      QStringList allowed;
      for (const QJsonValue &entry : param.value(QStringLiteral("enum")).toArray()) {
        if (tags.isEmpty() || tags.contains(entry.toObject().value(QStringLiteral("tag")).toString()))
          allowed << enumValue(entry);
      }
      if (!allowed.isEmpty() && !allowed.contains(effective.toString())) {
        const QString fallback = param.value(QStringLiteral("default")).toString();
        effective = allowed.contains(fallback) ? fallback : allowed.first();
      }
    }
    values.insert(key, effective);
  }
  return values;
}

void Run::interpret() {
  const Blueprint &blueprint = m_solver.blueprint;
  m_result.solver = &m_solver;
  m_result.layout = blueprint.layout;
  m_result.initializationTool = blueprint.initializationTool;
  for (const QString &path : m_setup.values.paths(QStringLiteral("case")))
    m_result.caseValues.insert(path, stored(path));
  m_result.applicablePrefixes << QStringLiteral("case");

  QMap<QString, int> counts;
  QVector<const RegionScope *> scopes;
  for (const RegionScope &scope : m_setup.tree.regions) {
    const Blueprint::RegionSpec *spec = blueprint.region(scope.type);
    if (!spec) {
      error(QStringLiteral("%1 has no %2 regions, so %3 is left out.").arg(m_solver.id, scope.type, scope.name),
            ScopePath::region(scope.name));
      continue;
    }
    counts[scope.type]++;
    scopes << &scope;
    m_result.regions << region(scope, *spec);
  }
  for (const Blueprint::RegionSpec &spec : blueprint.regions) {
    const int count = counts.value(spec.type);
    if (count < spec.min || (spec.max != Blueprint::kUnlimited && count > spec.max))
      error(QStringLiteral("%1 needs %2 %3 region(s) (at most %4); the case has %5.")
                .arg(m_solver.id, QString::number(spec.min), spec.type, countText(spec.max))
                .arg(count));
  }
  if (!m_result.multiRegion() && m_setup.tree.regions.size() > 1)
    error(QStringLiteral("%1 solves one region; this case has %2.").arg(m_solver.id).arg(m_setup.tree.regions.size()));

  interfaces();
  for (int i = 0; i < m_result.regions.size(); ++i) {
    patches(scopes[i], m_result.regions[i]);
    checks(m_result.regions[i]);
  }
}

EffectiveRegion Run::region(const RegionScope &scope, const Blueprint::RegionSpec &spec) {
  EffectiveRegion region;
  region.name = scope.name;
  region.type = scope.type;
  for (const QString &module : spec.modules) {
    const QJsonObject declared = m_catalog.module(module);
    if (strings(declared.value(QStringLiteral("regionTypes"))).contains(scope.type))
      region.modules << module;
    else
      error(QStringLiteral("The %1 module does not apply to a %2 region.").arg(module, scope.type));
  }
  region.materialKind = spec.materialKind;
  options(scope, region);
  material(scope, region);
  collections(scope, region);
  addons(scope, region);
  fields(region);
  defaultFieldsOfTheCase(scope, region);
  initialization(scope, region);
  // Kept as set: whether an override applies shows when the files are generated
  for (const auto &[name, target] : {std::pair{QStringLiteral("numerics"), &region.numerics},
                                     std::pair{QStringLiteral("operating"), &region.operating}}) {
    const QString prefix = ScopePath::region(scope.name) + QLatin1Char('/') + name;
    for (const QString &path : m_setup.values.paths(prefix))
      target->insert(path.mid(prefix.size() + 1), stored(path));
    m_result.applicablePrefixes << prefix;
  }
  return region;
}

void Run::options(const RegionScope &scope, EffectiveRegion &region) {
  for (const QString &module : region.modules) {
    const QJsonObject declared = m_catalog.module(module);
    for (const QJsonValue &optionValue : declared.value(QStringLiteral("options")).toArray()) {
      const QJsonObject option = optionValue.toObject();
      const QString key = option.value(QStringLiteral("key")).toString();
      const QString path = ScopePath::moduleOption(scope.name, module, key);
      const QJsonValue value = stored(path);
      QJsonValue effective = value.isUndefined() ? option.value(QStringLiteral("default")) : value;
      const QJsonArray values = option.value(QStringLiteral("enum")).toArray();
      if (!values.isEmpty()) {
        // The values the solver supports, if the option is filtered by one of its facets
        const QString facet = option.value(QStringLiteral("filterBySolverTag")).toString();
        const QStringList tags = facet.isEmpty() ? QStringList() : supportedTags(facet);
        QStringList allowed;
        for (const QJsonValue &entry : values) {
          const QString tag = entry.toObject().value(QStringLiteral("tag")).toString();
          if (facet.isEmpty() || tags.isEmpty() || tags.contains(tag))
            allowed << enumValue(entry);
        }
        const QString defaultValue = option.value(QStringLiteral("default")).toString();
        if (!allowed.contains(effective.toString()))
          // A stored value the solver cannot take is dormant, not lost
          effective = allowed.contains(defaultValue) ? defaultValue : (allowed.isEmpty() ? QString() : allowed.first());
        else
          use(path);
        if (value.isUndefined())
          use(path);
        const QString tag = enumEntry(values, effective.toString()).value(QStringLiteral("tag")).toString();
        if (!facet.isEmpty() && !tag.isEmpty())
          region.facets.insert(facet, tag);
      } else {
        use(path);
      }
      region.options.insert(module + QLatin1Char('/') + key, effective);
    }
    // Warnings that depend on several options, as "model" or "../rheology/model"
    for (const QJsonValue &warningValue : declared.value(QStringLiteral("warnings")).toArray()) {
      const QJsonObject warningObj = warningValue.toObject();
      const auto lookup = [&](const QString &key) {
        const QString full = key.startsWith(QLatin1String("../")) ? key.mid(3) : module + QLatin1Char('/') + key;
        return region.options.value(full, QJsonValue(QJsonValue::Undefined));
      };
      if (conditionHolds(warningObj.value(QStringLiteral("when")).toObject(), lookup))
        warning(warningObj.value(QStringLiteral("message")).toString(), ScopePath::region(scope.name));
    }
  }
}

void Run::material(const RegionScope &scope, EffectiveRegion &region) {
  if (region.materialKind.isEmpty())
    return;
  const QString path = ScopePath::region(scope.name) + QStringLiteral("/material");
  use(path);
  region.materialName = stored(path).toString();
  region.material = resolveMaterial(region.materialName, region.materialKind);
  if (region.materialName.isEmpty())
    error(QStringLiteral("The region %1 has no material.").arg(scope.name), path);
  else if (region.material.isEmpty())
    error(QStringLiteral("%1 is not a known %2 material.").arg(region.materialName, region.materialKind), path);
}

void Run::collections(const RegionScope &scope, EffectiveRegion &region) {
  for (const Blueprint::CollectionSpec &spec : m_solver.blueprint.collections) {
    if (!spec.regionType.isEmpty() && spec.regionType != scope.type)
      continue;
    EffectiveCollection collection;
    collection.name = spec.name;
    const QStringList items = spec.scope == QLatin1String("case") ? m_setup.tree.collections.value(spec.name)
                                                                    : scope.items(spec.name);
    if (items.size() < spec.min || (spec.max != Blueprint::kUnlimited && items.size() > spec.max))
      error(QStringLiteral("%1 needs %2 to %3 %4; the region %5 has %6.")
                .arg(m_solver.id, QString::number(spec.min), countText(spec.max), spec.name, scope.name)
                .arg(items.size()),
            ScopePath::region(scope.name) + QLatin1Char('/') + spec.name);
    QJsonArray params = m_catalog.itemSchema(spec.itemSchemaRef);
    for (const QJsonValue &param : spec.itemParams)
      params.append(param);
    for (const QString &name : items) {
      EffectiveItem item;
      item.name = name;
      const QString prefix = ScopePath::item(scope.name, spec.name, name);
      item.values = parameters(params, prefix);
      if (!spec.materialKind.isEmpty()) {
        use(prefix + QStringLiteral("/material"));
        item.materialName = stored(prefix + QStringLiteral("/material")).toString();
        item.material = resolveMaterial(item.materialName, spec.materialKind);
        if (item.material.isEmpty())
          error(QStringLiteral("%1 %2 has no %3 material.").arg(spec.name, name, spec.materialKind), prefix + QStringLiteral("/material"));
      }
      collection.items << item;
    }
    // Each pair of items, once
    for (int i = 0; i < items.size(); ++i) {
      for (int j = i + 1; j < items.size(); ++j) {
        QJsonArray pairParams;
        for (const QString &option : spec.pairOptions)
          pairParams.append(m_catalog.pairOption(option));
        collection.pairs.insert(ScopePath::pairKey(items[i], items[j]),
                                parameters(pairParams, ScopePath::pair(scope.name, spec.name, items[i], items[j])));
      }
    }
    region.collections << collection;
  }
}

void Run::addons(const RegionScope &scope, EffectiveRegion &region) {
  for (const QString &id : m_catalog.addonIds()) {
    const QStringList items = scope.items(kAddonPrefix + id);
    if (items.isEmpty())
      continue;
    const QJsonObject addon = m_catalog.addon(id);
    // An addon this solver cannot use stays in the project, dormant. A monitor says so,
    // as the user added it to see its graph
    const QString reason = BlueprintInterpreter::addonUnavailableReason(m_catalog, addon, m_solver, region, m_adapter);
    if (!reason.isEmpty()) {
      if (addon.value(QStringLiteral("category")).toString() == QLatin1String("monitor")) {
        for (const QString &item : items)
          warning(QStringLiteral("The monitor %1 is not written: %2").arg(item, reason), ScopePath::item(scope.name, kAddonPrefix + id, item));
      }
      continue;
    }
    if (addon.value(QStringLiteral("multiplicity")).toString() == QLatin1String("single") && items.size() > 1)
      error(QStringLiteral("A region takes one %1; %2 has %3.").arg(addon.value(QStringLiteral("label")).toString(), scope.name)
                .arg(items.size()));
    const bool needsZone = strings(addon.value(QStringLiteral("requires"))).contains(QStringLiteral("cellZones"));
    QJsonObject zoneCondition;
    for (const QJsonValue &param : addon.value(QStringLiteral("params")).toArray()) {
      if (param.toObject().value(QStringLiteral("key")).toString() == QLatin1String("cellZone"))
        zoneCondition = param.toObject().value(QStringLiteral("visibleIf")).toObject();
    }
    for (const QString &item : items) {
      EffectiveAddon instance;
      instance.addon = id;
      instance.item = item;
      instance.params = parameters(addon.value(QStringLiteral("params")).toArray(), ScopePath::item(scope.name, kAddonPrefix + id, item));
      // A phase's field by default: the first phase's fraction (interfaceHeight's liquid)
      if (const EffectiveCollection *phases = region.collection(QStringLiteral("phases")); phases && !phases->items.isEmpty()) {
        for (auto it = instance.params.begin(); it != instance.params.end(); ++it) {
          if (it.value().toString() == QLatin1String("${firstFraction}"))
            it.value() = QStringLiteral("alpha.") + phases->items.first().name;
        }
      }
      // A heat source of the whole region needs no zone
      const bool usesZone = needsZone && conditionHolds(zoneCondition, [&instance](const QString &key) { return instance.params.value(key); });
      if (usesZone && instance.params.value(QStringLiteral("cellZone")).toString().isEmpty()) {
        const QJsonValue selector = instance.params.value(QStringLiteral("selector"));
        if (selector.isObject() && m_catalog.selectorErrors(selector).isEmpty()) {
          // topoSet makes a zone of the instance's name from the selector
          instance.params.insert(QStringLiteral("cellZone"), item);
          instance.zoneFromSelector = true;
        } else {
          error(QStringLiteral("%1 %2 needs a cell zone: name one of the mesh, or choose where to make it.")
                    .arg(addon.value(QStringLiteral("label")).toString(), item),
                ScopePath::item(scope.name, kAddonPrefix + id, item) + QStringLiteral("/cellZone"));
        }
      }
      region.addons << instance;
    }
  }
}

// A monitor's fields left at their default (a probe's p and U) keep only those the case has,
// as interFoam has p_rgh and no p: a new probe was an error before anything was chosen. A list
// the user chose is kept as it is, and its checks say what is wrong with it
void Run::defaultFieldsOfTheCase(const RegionScope &scope, EffectiveRegion &region) {
  for (EffectiveAddon &instance : region.addons) {
    for (const QJsonValue &paramValue : m_catalog.addon(instance.addon).value(QStringLiteral("params")).toArray()) {
      const QJsonObject param = paramValue.toObject();
      if (param.value(QStringLiteral("type")).toString() != QLatin1String("fields"))
        continue;
      const QString key = param.value(QStringLiteral("key")).toString();
      if (!stored(ScopePath::item(scope.name, kAddonPrefix + instance.addon, instance.item) + QLatin1Char('/') + key).isUndefined())
        continue;
      QJsonArray kept;
      for (const QString &name : strings(instance.params.value(key))) {
        if (region.field(name))
          kept.append(name);
      }
      if (!kept.isEmpty())
        instance.params.insert(key, kept);
    }
  }
}

void Run::fields(EffectiveRegion &region) {
  struct Entry {
    QString id;
    QJsonObject spec;
    QString item;
  };
  QVector<Entry> entries;
  const auto addCatalogField = [&](const QString &id, const QString &item) {
    QJsonObject spec = m_catalog.field(id);
    if (spec.isEmpty()) {
      error(QStringLiteral("Unknown field %1.").arg(id));
      return;
    }
    if (!item.isEmpty())
      spec.insert(QStringLiteral("name"), fillTemplate(spec.value(QStringLiteral("name")).toString(), item));
    entries.append({id, spec, item});
  };

  QMap<QString, QString> replaced;
  for (const QString &module : region.modules) {
    const QJsonObject declared = m_catalog.module(module);
    QStringList ids = strings(declared.value(QStringLiteral("fields")));
    for (const QJsonValue &optionValue : declared.value(QStringLiteral("options")).toArray()) {
      const QJsonObject option = optionValue.toObject();
      const QString value = region.option(module, option.value(QStringLiteral("key")).toString()).toString();
      ids += strings(enumEntry(option.value(QStringLiteral("enum")).toArray(), value).value(QStringLiteral("fields")));
    }
    for (const QJsonValue &conditionalValue : declared.value(QStringLiteral("conditionalFields")).toArray()) {
      const QJsonObject conditional = conditionalValue.toObject();
      const auto lookup = [&](const QString &key) {
        const QString full = key.startsWith(QLatin1String("../")) ? key.mid(3) : module + QLatin1Char('/') + key;
        return region.options.value(full, QJsonValue(QJsonValue::Undefined));
      };
      if (conditionHolds(conditional.value(QStringLiteral("when")).toObject(), lookup))
        ids += strings(conditional.value(QStringLiteral("fields")));
    }
    for (const QString &id : ids)
      addCatalogField(id, {});
    const QJsonObject replaces = declared.value(QStringLiteral("replacesFields")).toObject();
    for (auto it = replaces.begin(); it != replaces.end(); ++it)
      replaced.insert(it.key(), it.value().toString());
  }

  for (const EffectiveCollection &collection : region.collections) {
    const Blueprint::CollectionSpec *collectionSpec = m_solver.blueprint.collection(collection.name);
    QStringList items = collection.itemNames();
    if (collectionSpec->fieldsFor == QLatin1String("allButLast") && !items.isEmpty())
      items.removeLast();
    for (const QJsonValue &fieldTemplate : collectionSpec->fieldTemplates) {
      for (const QString &item : items) {
        if (fieldTemplate.isString()) {
          const QString id = m_catalog.fieldIdByName(fieldTemplate.toString());
          if (id.isEmpty())
            error(QStringLiteral("No field of the catalog is named %1.").arg(fieldTemplate.toString()));
          else
            addCatalogField(id, item);
        } else {
          // Written out in the blueprint: a collection needs no catalog entry
          QJsonObject written = fieldTemplate.toObject();
          const QString name = written.value(QStringLiteral("name")).toString();
          written.insert(QStringLiteral("name"), fillTemplate(name, item));
          if (!written.contains(QStringLiteral("class")))
            written.insert(QStringLiteral("class"), written.value(QStringLiteral("kind")).toString() == QLatin1String("vector")
                                                        ? QStringLiteral("volVectorField")
                                                        : QStringLiteral("volScalarField"));
          if (!written.contains(QStringLiteral("internalDefault")))
            written.insert(QStringLiteral("internalDefault"), 0);
          entries.append({name, written, item});
        }
      }
    }
  }

  for (const EffectiveAddon &addon : region.addons) {
    for (const QString &id : strings(m_catalog.addon(addon.addon).value(QStringLiteral("addsFields"))))
      addCatalogField(id, addon.item);
  }

  // A module may replace another's field in place: p becomes p_rgh with gravity
  for (auto it = replaced.cbegin(); it != replaced.cend(); ++it) {
    const QJsonObject replacement = m_catalog.field(it.value());
    for (Entry &entry : entries) {
      if (entry.id == it.key())
        entry = {it.value(), replacement, {}};
    }
  }

  QStringList names;
  for (const Entry &entry : entries) {
    const QString name = entry.spec.value(QStringLiteral("name")).toString();
    if (names.contains(name))
      continue;
    names << name;
    EffectiveField field;
    field.id = entry.id;
    field.name = name;
    field.spec = entry.spec;
    field.item = entry.item;
    const QString path = ScopePath::region(region.name) + QStringLiteral("/initialFields/") + name;
    // A field the solver starts from another (initialFrom) has no value of its own to set
    const bool fromOther = entry.spec.contains(QStringLiteral("initialFrom"));
    if (!fromOther)
      use(path);
    const QJsonValue value = fromOther ? QJsonValue(QJsonValue::Undefined) : stored(path);
    field.internal = value.isUndefined() ? entry.spec.value(QStringLiteral("internalDefault")) : value;
    region.fields << field;
  }
  for (EffectiveField &field : region.fields) {
    if (const EffectiveField *source = region.field(field.spec.value(QStringLiteral("initialFrom")).toString()))
      field.internal = source->internal;
  }
}

void Run::initialization(const RegionScope &scope, EffectiveRegion &region) {
  const QStringList items = scope.items(kInitialization);
  if (items.isEmpty())
    return;
  // Items stay dormant unless this solver initialises with setFields
  if (m_solver.blueprint.initializationTool != QLatin1String("setFields"))
    return;
  QVector<QRegularExpression> allowed;
  for (const QString &pattern : m_solver.blueprint.initializationFields)
    allowed << templatePattern(pattern);
  for (const QString &name : items) {
    InitializationItem item;
    item.name = name;
    const QString prefix = ScopePath::item(scope.name, kInitialization, name);
    use(prefix + QStringLiteral("/selector"));
    const QJsonValue selector = stored(prefix + QStringLiteral("/selector"));
    const QStringList problems = m_catalog.selectorErrors(selector);
    if (!problems.isEmpty())
      error(QStringLiteral("Initialization %1: choose where it applies (%2).").arg(name, problems.join(QStringLiteral("; "))),
            prefix + QStringLiteral("/selector"));
    item.selector = selector.toObject();
    const QString valuesPrefix = prefix + QStringLiteral("/values");
    for (const QString &path : m_setup.values.paths(valuesPrefix)) {
      const QString field = path.mid(valuesPrefix.size() + 1);
      bool fieldAllowed = false;
      for (const QRegularExpression &pattern : allowed)
        fieldAllowed = fieldAllowed || pattern.match(field).hasMatch();
      // A field this solver does not have, or cannot set, is dormant
      if (!fieldAllowed || !region.hasField(field))
        continue;
      use(path);
      item.values.insert(field, stored(path));
    }
    if (item.values.isEmpty())
      warning(QStringLiteral("Initialization %1 sets no field this solver has.").arg(name), prefix);
    region.initialization << item;
  }
}

// TODO: regions from the mesh's cell zones (blueprint regionSource "cellZones"): meshing
// writes no named cell zones and one locationInMesh, so a multi-region case's regions and
// their patches are set by hand until it can make them.
void Run::interfaces() {
  const Blueprint &blueprint = m_solver.blueprint;
  if (blueprint.interfacePairs.isEmpty())
    return;
  const auto couples = [&](const QString &a, const QString &b) {
    for (const auto &pair : blueprint.interfacePairs) {
      if ((pair.first == a && pair.second == b) || (pair.first == b && pair.second == a))
        return true;
    }
    return false;
  };
  // Once split, the mesh names each side "<region>_to_<neighbour>"; before, every pair
  // of regions that can couple is taken to
  bool split = false;
  for (const RegionScope &scope : m_setup.tree.regions) {
    for (const QString &patch : scope.patches)
      split = split || patch.contains(QLatin1String("_to_"));
  }
  for (int i = 0; i < m_result.regions.size(); ++i) {
    for (int j = i + 1; j < m_result.regions.size(); ++j) {
      EffectiveRegion &first = m_result.regions[i];
      EffectiveRegion &second = m_result.regions[j];
      if (!couples(first.type, second.type))
        continue;
      const QString name = first.name + QStringLiteral("_to_") + second.name;
      const RegionScope *firstScope = m_setup.tree.region(first.name);
      if (split && !(firstScope && firstScope->patches.contains(name)))
        continue;
      m_result.interfaces << EffectiveInterface{name, first.name, second.name};
      m_result.applicablePrefixes << QStringLiteral("interfaces/") + name;
    }
  }
}

void Run::patches(const RegionScope *scope, EffectiveRegion &region) {
  QStringList names = scope->patches;
  QMap<QString, QString> neighbours;
  for (const EffectiveInterface &interface : m_result.interfaces) {
    if (interface.first == region.name)
      neighbours.insert(interface.first + QStringLiteral("_to_") + interface.second, interface.second);
    else if (interface.second == region.name)
      neighbours.insert(interface.second + QStringLiteral("_to_") + interface.first, interface.first);
  }
  for (auto it = neighbours.cbegin(); it != neighbours.cend(); ++it) {
    if (!names.contains(it.key()))
      names << it.key();
  }
  if (names.isEmpty()) {
    error(QStringLiteral("The region %1 has no patches: generate the mesh first.").arg(region.name), ScopePath::region(region.name));
    return;
  }

  for (const QString &name : names) {
    EffectivePatch patch;
    patch.name = name;
    const QString prefix = ScopePath::patch(region.name, name);
    use(prefix + QStringLiteral("/role"));
    m_result.applicablePrefixes << prefix + QStringLiteral("/preset");
    if (neighbours.contains(name)) {
      patch.role = kInterface;
      patch.neighbour = neighbours.value(name);
    } else {
      patch.role = stored(prefix + QStringLiteral("/role")).toString();
      // A solid's boundary is a wall unless it is a constraint, such as a 2D case's empty sides
      if (region.type == QLatin1String("solid") && patch.role.isEmpty())
        patch.role = QStringLiteral("wall");
    }
    if (region.type == QLatin1String("solid") && kRoles.contains(patch.role) && patch.role != QLatin1String("wall")) {
      error(QStringLiteral("The patch %1 is an %2, but a solid has only walls: make it a wall.").arg(name, patch.role),
            prefix + QStringLiteral("/role"));
    } else if (patch.role.isEmpty()) {
      error(QStringLiteral("The patch %1 has no role: make it an inlet, outlet, opening, or wall.").arg(name),
            prefix + QStringLiteral("/role"));
    } else if (!kRoles.contains(patch.role) && !kConstraintRoles.contains(patch.role) && patch.role != kInterface) {
      error(QStringLiteral("The patch %1 has an unknown role, %2.").arg(name, patch.role), prefix + QStringLiteral("/role"));
    } else {
      for (const EffectiveField &field : region.fields)
        patch.bcs.insert(field.name, condition(region, patch, field));
    }
    region.patches << patch;
  }
}

EffectiveBc Run::condition(const EffectiveRegion &region, const EffectivePatch &patch, const EffectiveField &field) {
  EffectiveBc bc;
  if (kConstraintRoles.contains(patch.role)) {
    // A constraint type is every field's condition there
    bc.type = patch.role;
    bc.editable = false;
    bc.constrains = QStringLiteral("none");
    return bc;
  }
  // An interface is a wall to the fields that do not couple
  const bool coupled = patch.role == kInterface && m_solver.blueprint.interfaceBcs.contains(field.name);
  const QString role = patch.role == kInterface ? QStringLiteral("wall") : patch.role;
  QString prefix = ScopePath::patch(region.name, patch.name) + QLatin1Char('/') + field.name;
  const QJsonObject choices = field.spec.value(QStringLiteral("bcByRole")).toObject().value(role).toObject();
  const auto requiresHold = [&](const QString &type) {
    return conditionHolds(m_catalog.bcType(type).value(QStringLiteral("requires")).toObject(), [&](const QString &facet) {
      return region.facets.contains(facet) ? QJsonValue(region.facets.value(facet)) : QJsonValue(QJsonValue::Undefined);
    });
  };

  if (coupled) {
    bc.type = m_solver.blueprint.interfaceBcs.value(field.name);
    bc.editable = false;
    // Both sides of an interface share its settings
    for (const EffectiveInterface &interface : m_result.interfaces) {
      if (patch.name == interface.first + QStringLiteral("_to_") + interface.second ||
          patch.name == interface.second + QStringLiteral("_to_") + interface.first)
        prefix = QStringLiteral("interfaces/") + interface.name + QLatin1Char('/') + field.name;
    }
  } else {
    if (choices.isEmpty()) {
      error(QStringLiteral("%1 has no condition for a patch that is an %2 (%3).").arg(field.name, role, patch.name),
            prefix);
      return bc;
    }
    bc.allowed = strings(choices.value(QStringLiteral("allowed")));
    const QString typePath = prefix + QStringLiteral("/type");
    const QString chosen = stored(typePath).toString();
    if (bc.allowed.contains(chosen)) {
      use(typePath);
      bc.type = chosen;
      if (!requiresHold(chosen))
        error(QStringLiteral("%1 on %2 needs another turbulence model: %3.")
                  .arg(chosen, patch.name,
                       strings(m_catalog.bcType(chosen).value(QStringLiteral("requires")).toObject().value(QStringLiteral("turbulence")))
                           .join(QStringLiteral(" or "))),
              typePath);
    } else {
      // Unset, or a condition this role or field does not take here: the default
      if (chosen.isEmpty())
        use(typePath);
      const QJsonValue defaults = choices.value(QStringLiteral("default"));
      if (defaults.isString()) {
        bc.type = defaults.toString();
      } else {
        for (const QJsonValue &choiceValue : defaults.toArray()) {
          const QJsonObject choice = choiceValue.toObject();
          if (conditionHolds(choice.value(QStringLiteral("when")).toObject(), [&](const QString &key) {
                return region.options.value(key, QJsonValue(QJsonValue::Undefined));
              })) {
            bc.type = choice.value(QStringLiteral("bc")).toString();
            break;
          }
        }
      }
      if (!requiresHold(bc.type)) {
        for (const QString &type : bc.allowed) {
          if (requiresHold(type)) {
            bc.type = type;
            break;
          }
        }
      }
    }
  }

  const QJsonObject type = m_catalog.bcType(bc.type);
  bc.constrains = type.value(QStringLiteral("constrains")).toString();
  const QJsonValue roleDefault = field.spec.value(QStringLiteral("roleDefaults")).toObject().value(role);
  // The field's own defaults for this condition, such as k's fixed value
  const QJsonObject fieldDefaults = field.spec.value(QStringLiteral("bcDefaults")).toObject().value(bc.type).toObject();
  const EffectiveCollection *phases = region.collection(QStringLiteral("phases"));
  const QString firstFraction = phases && !phases->items.isEmpty() ? QStringLiteral("alpha.") + phases->items.first().name : QString();
  for (const QJsonValue &paramValue : type.value(QStringLiteral("parameters")).toArray()) {
    const QJsonObject param = paramValue.toObject();
    const QString key = param.value(QStringLiteral("key")).toString();
    const QString path = prefix + QLatin1Char('/') + key;
    use(path);
    const QJsonValue value = stored(path);
    bc.params.insert(key, value.isUndefined()
                              ? resolveDefault(fieldDefaults.contains(key) ? fieldDefaults.value(key) : param.value(QStringLiteral("default")),
                                               roleDefault, field.internal, region.type, region.material, firstFraction)
                              : value);
  }
  return bc;
}

void Run::checks(const EffectiveRegion &region) {
  addonChecks(region);
  // A rotating zone where the fork does not turn its walls by itself (the Foundation's
  // MRFZone stops unless some wall's U is of the MRF kind)
  if (m_adapter && !m_adapter->supports(QStringLiteral("MRF:rotatingWallsByZone"))) {
    bool rotating = false, rotatingWall = false;
    for (const EffectiveAddon &addon : region.addons)
      rotating = rotating || addon.addon == QLatin1String("MRF");
    for (const EffectivePatch &patch : region.patches)
      rotatingWall = rotatingWall || patch.bcs.value(QStringLiteral("U")).type == QLatin1String("rotatingWall");
    if (rotating && !rotatingWall)
      error(QStringLiteral("The rotating zone needs the walls that turn with it (an impeller's) given Rotating Wall (MRF) "
                           "for U: this OpenFOAM stops without one."));
  }
  valueChecks(region);
  fractionChecks(region);
  selectorChecks(region);
  for (const EffectivePatch &patch : region.patches) {
    if (patch.role != QLatin1String("inlet"))
      continue;
    const bool velocity = patch.bcs.value(QStringLiteral("U")).constrains == QLatin1String("value");
    for (const QString &pressure : {QStringLiteral("p"), QStringLiteral("p_rgh")}) {
      if (velocity && patch.bcs.contains(pressure) && patch.bcs.value(pressure).constrains == QLatin1String("value"))
        warning(QStringLiteral("The inlet %1 fixes both the velocity and the pressure, which over-constrains the flow.")
                    .arg(patch.name),
                ScopePath::patch(region.name, patch.name));
    }
  }
  // A solid's p (conjugate heat transfer) is read, not solved
  const bool hasPressure = region.type != QLatin1String("solid") &&
                           (region.hasField(QStringLiteral("p")) || region.hasField(QStringLiteral("p_rgh")));
  if (hasPressure && !region.patches.isEmpty() && !region.fixesPressure())
    warning(region.operating.contains(QStringLiteral("pRefPoint"))
                ? QStringLiteral("No patch of %1 fixes the pressure, so its level is set at a point (pRefPoint).").arg(region.name)
                : QStringLiteral("No patch of %1 fixes the pressure, so its level is set in one cell (pRefCell).").arg(region.name),
            ScopePath::region(region.name));
  if (region.type == QLatin1String("fluid") && !region.patches.isEmpty()) {
    bool inflow = false;
    for (const EffectivePatch &patch : region.patches)
      inflow = inflow || patch.role == QLatin1String("inlet") || patch.role == QLatin1String("opening");
    if (!inflow && region.hasField(QStringLiteral("U")) && !region.hasModule(QStringLiteral("gravity")))
      warning(QStringLiteral("No patch of %1 is an inlet or opening, so nothing drives the flow.").arg(region.name),
              ScopePath::region(region.name));
  }
}

namespace {

// What fields.json's positive, min, and max say is wrong with a value, or empty
QString outOfBounds(const QJsonObject &spec, const QJsonValue &value) {
  if (!value.isDouble())
    return {};
  const double number = value.toDouble();
  const QString unit = spec.value(QStringLiteral("unit")).toString();
  const QString suffix = unit.isEmpty() ? QString() : QLatin1Char(' ') + unit;
  if (spec.value(QStringLiteral("positive")).toBool() && number <= 0)
    return QStringLiteral("must be above 0%1, as it is absolute").arg(suffix);
  const bool hasMin = spec.contains(QStringLiteral("min")), hasMax = spec.contains(QStringLiteral("max"));
  const double low = spec.value(QStringLiteral("min")).toDouble(), high = spec.value(QStringLiteral("max")).toDouble();
  if ((hasMin && number < low) || (hasMax && number > high)) {
    if (hasMin && hasMax)
      return QStringLiteral("must be between %1 and %2%3").arg(low).arg(high).arg(suffix);
    return hasMin ? QStringLiteral("must be at least %1%2").arg(low).arg(suffix) : QStringLiteral("must be at most %1%2").arg(high).arg(suffix);
  }
  return {};
}

bool sumsToOne(double sum) { return std::abs(sum - 1) <= 1e-6; }

} // namespace

void Run::valueChecks(const EffectiveRegion &region) {
  // An absolute temperature or pressure (positive), or a fraction (min 0, max 1): its
  // internal value, every value of its conditions but a gradient, and what setFields sets
  for (const EffectiveField &field : region.fields) {
    const QString label = field.spec.value(QStringLiteral("label")).toString();
    if (const QString problem = outOfBounds(field.spec, field.internal); !problem.isEmpty())
      error(QStringLiteral("The initial %1 (%2) %3.").arg(label.toLower(), field.name, problem),
            ScopePath::region(region.name) + QStringLiteral("/initialFields/") + field.name);
    for (const EffectivePatch &patch : region.patches) {
      const auto bc = patch.bcs.constFind(field.name);
      if (bc == patch.bcs.cend())
        continue;
      for (const QJsonValue &parameterValue : m_catalog.bcType(bc->type).value(QStringLiteral("parameters")).toArray()) {
        const QJsonObject parameter = parameterValue.toObject();
        const QString key = parameter.value(QStringLiteral("key")).toString();
        if (parameter.value(QStringLiteral("type")).toString() != QLatin1String("fieldValue") || key == QLatin1String("gradient"))
          continue;
        if (const QString problem = outOfBounds(field.spec, bc->params.value(key)); !problem.isEmpty())
          error(QStringLiteral("%1 on %2: %3 %4.").arg(field.name, patch.name, parameter.value(QStringLiteral("label")).toString(key), problem),
                ScopePath::patch(region.name, patch.name) + QLatin1Char('/') + field.name + QLatin1Char('/') + key);
      }
    }
    for (const InitializationItem &item : region.initialization) {
      if (const QString problem = outOfBounds(field.spec, item.values.value(field.name)); !problem.isEmpty())
        error(QStringLiteral("Initialization %1: %2 %3.").arg(item.name, field.name, problem),
              ScopePath::item(region.name, kInitialization, item.name) + QStringLiteral("/values/") + field.name);
    }
  }
}

void Run::fractionChecks(const EffectiveRegion &region) {
  // Fractions that sum to 1 (fields.json's sumsToOne): every phase's, where each is solved
  QStringList fractions;
  for (const EffectiveField &field : region.fields) {
    if (field.spec.value(QStringLiteral("sumsToOne")).toBool())
      fractions << field.name;
  }
  if (fractions.size() < 2)
    return;
  const auto describe = [&](const QMap<QString, double> &values) {
    QStringList parts;
    for (const QString &name : fractions)
      parts << QStringLiteral("%1 %2").arg(name).arg(values.value(name));
    return parts.join(QStringLiteral(", "));
  };
  const auto total = [](const QMap<QString, double> &values) {
    double sum = 0;
    for (const double value : values)
      sum += value;
    return sum;
  };

  // Inside: the initial values, then what setFields sets everywhere (defaultFieldValues)
  QMap<QString, double> defaults;
  for (const QString &name : fractions)
    defaults.insert(name, region.field(name)->internal.toDouble());
  if (!sumsToOne(total(defaults)))
    error(QStringLiteral("The initial phase fractions sum to %1 (%2), not 1: give the phase that fills the domain 1.")
              .arg(total(defaults))
              .arg(describe(defaults)),
          ScopePath::region(region.name) + QStringLiteral("/initialFields"));
  for (const InitializationItem &item : region.initialization) {
    if (Selector::selectsEverything(item.selector)) {
      for (const QString &name : fractions) {
        if (item.values.contains(name))
          defaults.insert(name, item.values.value(name).toDouble());
      }
    }
  }
  // In each region setFields sets: its values, and the others' starting values
  for (const InitializationItem &item : region.initialization) {
    bool setsOne = false;
    QMap<QString, double> inside = defaults;
    for (const QString &name : fractions) {
      if (item.values.contains(name)) {
        setsOne = true;
        inside.insert(name, item.values.value(name).toDouble());
      }
    }
    if (setsOne && !sumsToOne(total(inside)))
      error(QStringLiteral("Initialization %1: the phase fractions there sum to %2 (%3), not 1. A fraction it does not set keeps "
                           "its initial value.")
                .arg(item.name)
                .arg(total(inside))
                .arg(describe(inside)),
            ScopePath::item(region.name, kInitialization, item.name) + QStringLiteral("/values"));
  }
  // What flows in at an inlet, outlet, or opening: each fraction's fixed or backflow value
  for (const EffectivePatch &patch : region.patches) {
    QMap<QString, double> inflow;
    for (const QString &name : fractions) {
      const EffectiveBc bc = patch.bcs.value(name);
      const QString key = bc.type == QLatin1String("fixedValue")    ? QStringLiteral("value")
                          : bc.type == QLatin1String("inletOutlet") ? QStringLiteral("inletValue")
                                                                    : QString();
      if (!key.isEmpty() && bc.params.value(key).isDouble())
        inflow.insert(name, bc.params.value(key).toDouble());
    }
    if (inflow.size() == fractions.size() && !sumsToOne(total(inflow)))
      error(QStringLiteral("At %1 the phase fractions that flow in sum to %2 (%3), not 1: give the phase that enters there 1.")
                .arg(patch.name)
                .arg(total(inflow))
                .arg(describe(inflow)),
            ScopePath::patch(region.name, patch.name));
  }
}

void Run::selectorChecks(const EffectiveRegion &region) {
  for (const InitializationItem &item : region.initialization) {
    for (const QString &problem : Selector::problems(item.selector))
      error(QStringLiteral("Initialization %1: %2").arg(item.name, problem),
            ScopePath::item(region.name, kInitialization, item.name) + QStringLiteral("/selector"));
  }
}

void Run::addonChecks(const EffectiveRegion &region) {
  QStringList patchNames;
  for (const EffectivePatch &patch : region.patches)
    patchNames << patch.name;
  const QStringList fieldNames = region.fieldNames();
  // controlDict's functions by name: the residuals STORM always writes, and each addon's
  QSet<QString> functionNames = {QStringLiteral("residuals")};
  for (const EffectiveAddon &instance : region.addons) {
    const QJsonObject addon = m_catalog.addon(instance.addon);
    const QString label = addon.value(QStringLiteral("label")).toString();
    const QString itemPath = ScopePath::item(region.name, kAddonPrefix + instance.addon, instance.item);
    bool isFunction = false;
    for (const QJsonValue &contribution : addon.value(QStringLiteral("contributes")).toArray())
      isFunction = isFunction || contribution.toObject().value(QStringLiteral("target")).toString() == QLatin1String("controlDict");
    if (isFunction && functionNames.contains(instance.item))
      error(QStringLiteral("Two of controlDict's functions would be named %1; remove one of them and add it under another name.").arg(instance.item),
            itemPath);
    if (isFunction)
      functionNames.insert(instance.item);
    for (const QJsonValue &paramValue : addon.value(QStringLiteral("params")).toArray()) {
      const QJsonObject param = paramValue.toObject();
      const QString key = param.value(QStringLiteral("key")).toString();
      const QString type = param.value(QStringLiteral("type")).toString();
      const QString what = param.value(QStringLiteral("label")).toString(key).toLower();
      const QJsonValue value = instance.params.value(key);
      const QString path = itemPath + QLatin1Char('/') + key;
      if (isEmptyValue(value)) {
        if (param.value(QStringLiteral("required")).toBool())
          error(QStringLiteral("%1 %2: choose its %3.").arg(label, instance.item, what), path);
        continue;
      }
      const QStringList names = value.isArray() ? strings(value) : QStringList{value.toString()};
      if (type == QLatin1String("patch") || type == QLatin1String("patches")) {
        // Before a mesh, the region has no patches to check against
        for (const QString &name : names) {
          if (!patchNames.isEmpty() && !patchNames.contains(name))
            error(QStringLiteral("%1 %2: the mesh has no patch %3.").arg(label, instance.item, name), path);
        }
      } else if (type == QLatin1String("field") || type == QLatin1String("fields")) {
        const QStringList kinds = strings(param.value(QStringLiteral("fieldKinds")));
        for (const QString &name : names) {
          const EffectiveField *field = region.field(name);
          if (!field)
            error(QStringLiteral("%1 %2: this case has no field %3; it has %4.")
                      .arg(label, instance.item, name, fieldNames.join(QStringLiteral(", "))),
                  path);
          else if (!kinds.isEmpty() && !kinds.contains(field->kind()))
            error(QStringLiteral("%1 %2: %3 is a %4 field; choose a %5 one.")
                      .arg(label, instance.item, name, field->kind(), kinds.join(QStringLiteral(" or "))),
                  path);
        }
      } else if (type == QLatin1String("phase")) {
        // A phase's solved fraction (interfaceHeight's liquid)
        if (!region.field(names.first()))
          error(QStringLiteral("%1 %2: %3 is not a phase whose fraction this solver solves.")
                    .arg(label, instance.item, names.first().mid(names.first().startsWith(QLatin1String("alpha.")) ? 6 : 0)),
                path);
      } else if (type == QLatin1String("monitor")) {
        const EffectiveAddon *source = nullptr;
        for (const EffectiveAddon &other : region.addons) {
          if (other.item == names.first() && &other != &instance)
            source = &other;
        }
        if (!source)
          error(QStringLiteral("%1 %2: there is no monitor %3.").arg(label, instance.item, names.first()), path);
        else if (m_catalog.addon(source->addon).value(QStringLiteral("monitor")).toObject().value(QStringLiteral("results")).toArray().isEmpty())
          error(QStringLiteral("%1 %2: %3 records nothing it can average; choose a patch or volume value, a flow rate, a "
                               "uniformity index, or force coefficients.")
                    .arg(label, instance.item, names.first()),
                path);
      }
    }
  }
}

} // namespace

QString BlueprintInterpreter::addonUnavailableReason(const Catalog &catalog, const QJsonObject &addon, const SolverDefinition &solver,
                                                     const EffectiveRegion &region, const IForkAdapter *adapter) {
  const QJsonObject appliesTo = addon.value(QStringLiteral("appliesTo")).toObject();
  const QStringList modules = strings(appliesTo.value(QStringLiteral("modules")));
  bool hasModule = modules.isEmpty();
  for (const QString &module : modules)
    hasModule = hasModule || region.hasModule(module);
  if (!hasModule) {
    QStringList labels;
    for (const QString &module : modules)
      labels << catalog.module(module).value(QStringLiteral("label")).toString(module).toLower();
    return QStringLiteral("only for a solver with %1, which %2 does not have.").arg(labels.join(QStringLiteral(" or ")), solver.id);
  }
  // A solver's tags, or what the region's settings choose where they choose: simpleFoam
  // takes laminar and RANS, and its turbulence model picks one
  const QJsonObject tags = appliesTo.value(QStringLiteral("tags")).toObject();
  for (auto it = tags.begin(); it != tags.end(); ++it) {
    const QStringList has = region.facets.contains(it.key()) ? QStringList{region.facets.value(it.key())} : solver.tags.value(it.key());
    bool matches = false;
    for (const QString &tag : has)
      matches = matches || valueMatches(QJsonValue(tag), it.value());
    if (!matches) {
      QStringList hasTexts;
      for (const QString &tag : has)
        hasTexts << tagText(tag);
      return QStringLiteral("only for %1 solvers; %2 is %3.")
          .arg(tagTexts(it.value()).join(QStringLiteral(" or ")), solver.id, hasTexts.join(QStringLiteral(", ")));
    }
  }
  const QJsonObject facets = appliesTo.value(QStringLiteral("facets")).toObject();
  for (auto it = facets.begin(); it != facets.end(); ++it) {
    const QString tag = region.facets.value(it.key());
    if (!valueMatches(QJsonValue(tag), it.value()))
      return QStringLiteral("only with %1 %2; this case's is %3.")
          .arg(tagTexts(it.value()).join(QStringLiteral(" or ")), it.key(), tag.isEmpty() ? QStringLiteral("none") : tagText(tag));
  }
  const QString feature = addon.value(QStringLiteral("monitor")).toObject().value(QStringLiteral("feature")).toString();
  if (!feature.isEmpty()) {
    if (!adapter)
      return QStringLiteral("which OpenFOAM will run it is not known.");
    if (!adapter->supports(feature))
      return adapter->missingFeatureReason(feature);
  }
  return {};
}

BlueprintInterpreter::BlueprintInterpreter(const Catalog &catalog, const IForkAdapter *adapter)
    : m_catalog(catalog), m_adapter(adapter) {}

QStringList BlueprintInterpreter::roles() { return kRoles + kConstraintRoles; }

QStringList BlueprintInterpreter::constraintRoles() { return kConstraintRoles; }

EffectiveCase BlueprintInterpreter::interpret(const SolverDefinition &solver, const CaseSetup &setup) const {
  EffectiveCase result;
  Run(solver, setup, m_catalog, m_adapter, result).interpret();
  // A parameter or a setting's expression without a value: the number it holds no longer
  // follows, so nothing is written until it does
  result.issues += Parameters::problems(setup);
  return result;
}

bool BlueprintInterpreter::presetFits(const QString &presetId, const EffectiveRegion *region) const {
  const QJsonObject preset = m_catalog.preset(presetId);
  if (preset.isEmpty() || !region)
    return false;
  const QJsonArray regionTypes = preset.value(QStringLiteral("regionTypes")).toArray();
  if (!regionTypes.isEmpty() && !regionTypes.contains(QJsonValue(region->type)))
    return false;
  for (const QString &module : strings(preset.value(QStringLiteral("modules")))) {
    if (!region->hasModule(module))
      return false;
  }
  const QString role = preset.value(QStringLiteral("role")).toString();
  const QJsonObject fields = preset.value(QStringLiteral("fields")).toObject();
  for (const QString &needed : strings(preset.value(QStringLiteral("needs")))) {
    // By name, else by its id in fields.json (alpha: interFoam's one solved fraction)
    const EffectiveField *field = region->field(needed);
    for (const EffectiveField &candidate : region->fields) {
      if (!field && candidate.id == needed)
        field = &candidate;
    }
    if (!field)
      return false;
    QJsonValue choices = fields.value(field->id);
    if (choices.isUndefined())
      choices = fields.value(field->name);
    const QStringList allowed =
        strings(field->spec.value(QStringLiteral("bcByRole")).toObject().value(role).toObject().value(QStringLiteral("allowed")));
    bool takes = false;
    for (const QJsonValue &choice : choices.isArray() ? choices.toArray() : QJsonArray{choices})
      takes = takes || allowed.contains(choice.toObject().value(QStringLiteral("bc")).toString());
    if (!takes)
      return false;
  }
  return true;
}

QJsonObject BlueprintInterpreter::presetInputDefaults(const QString &presetId, const EffectiveRegion *region) const {
  const QJsonObject preset = m_catalog.preset(presetId);
  QJsonObject defaults;
  for (const QJsonValue &inputValue : preset.value(QStringLiteral("inputs")).toArray()) {
    const QJsonObject input = inputValue.toObject();
    defaults.insert(input.value(QStringLiteral("key")).toString(), input.value(QStringLiteral("default")));
  }
  // Where the region has a field the inputs mean otherwise, such as an absolute p_rgh
  const QJsonObject byField = preset.value(QStringLiteral("inputDefaults")).toObject();
  for (auto it = byField.begin(); region && it != byField.end(); ++it) {
    bool has = false;
    for (const EffectiveField &field : region->fields)
      has = has || field.id == it.key();
    if (!has)
      continue;
    const QJsonObject values = it.value().toObject();
    for (auto value = values.begin(); value != values.end(); ++value)
      defaults.insert(value.key(), value.value());
  }
  // A phase input's default: the first phase's fraction
  const EffectiveCollection *phases = region ? region->collection(QStringLiteral("phases")) : nullptr;
  for (auto it = defaults.begin(); it != defaults.end(); ++it) {
    if (it.value().toString() == QLatin1String("${firstFraction}"))
      it.value() = phases && !phases->items.isEmpty() ? QJsonValue(QStringLiteral("alpha.") + phases->items.first().name) : QJsonValue();
  }
  return defaults;
}

QList<Issue> BlueprintInterpreter::applyPreset(const SolverDefinition &solver, CaseSetup &setup, const QString &regionName,
                                                const QString &patchName, const QString &presetId, const QJsonObject &given) const {
  const QJsonObject preset = m_catalog.preset(presetId);
  if (preset.isEmpty())
    return {Issue::error(QStringLiteral("Unknown preset %1.").arg(presetId))};
  const RegionScope *scope = setup.tree.region(regionName);
  if (!scope || !scope->patches.contains(patchName))
    return {Issue::error(QStringLiteral("%1 has no patch %2.").arg(regionName, patchName))};

  // The inputs, given or defaulted for this solver's fields
  const EffectiveCase before = interpret(solver, setup);
  if (!presetFits(presetId, before.region(regionName)))
    return {Issue::error(QStringLiteral("%1 cannot be a %2 with %3.")
                             .arg(patchName, preset.value(QStringLiteral("label")).toString(), solver.id))};
  QJsonObject inputs;
  const QJsonObject defaults = presetInputDefaults(presetId, before.region(regionName));
  for (auto it = defaults.begin(); it != defaults.end(); ++it)
    inputs.insert(it.key(), given.contains(it.key()) ? given.value(it.key()) : it.value());
  const QString prefix = ScopePath::patch(regionName, patchName);
  setup.values.removeWithin(prefix + QStringLiteral("/preset"));
  setup.values.set(prefix + QStringLiteral("/role"), preset.value(QStringLiteral("role")));
  setup.values.set(prefix + QStringLiteral("/preset/kind"), presetId);
  for (auto it = inputs.begin(); it != inputs.end(); ++it)
    setup.values.set(prefix + QStringLiteral("/preset/") + it.key(), it.value());

  const auto fill = [&](const QJsonValue &value) -> QJsonValue {
    if (!value.isString())
      return value;
    const QString text = value.toString();
    static const QRegularExpression kWhole(QStringLiteral(R"(^\$\{(\w+)\}$)"));
    if (const QRegularExpressionMatch match = kWhole.match(text); match.hasMatch())
      return inputs.value(match.captured(1));
    QString filled = text;
    for (auto it = inputs.begin(); it != inputs.end(); ++it)
      filled.replace(QStringLiteral("${%1}").arg(it.key()), it.value().isDouble() ? foamNumber(it.value().toDouble()) : it.value().toString());
    bool ok = false;
    const double number = filled.toDouble(&ok);
    return ok ? QJsonValue(number) : QJsonValue(filled);
  };

  const EffectiveCase effective = interpret(solver, setup);
  const EffectiveRegion *region = effective.region(regionName);
  if (!region)
    return {Issue::error(QStringLiteral("%1 has no region %2.").arg(solver.id, regionName))};
  const QJsonObject fields = preset.value(QStringLiteral("fields")).toObject();
  for (const EffectiveField &field : region->fields) {
    // By id first: a buoyant solver's p (p_buoyant) is not an incompressible one's
    QJsonValue choices = fields.value(field.id);
    if (choices.isUndefined())
      choices = fields.value(field.name);
    if (choices.isUndefined())
      choices = fields.value(QStringLiteral("*"));
    if (choices.isUndefined())
      continue;
    const QJsonArray list = choices.isArray() ? choices.toArray() : QJsonArray{choices};
    QJsonObject chosen;
    for (const QJsonValue &choiceValue : list) {
      const QJsonObject choice = choiceValue.toObject();
      if (conditionHolds(choice.value(QStringLiteral("when")).toObject(), [&](const QString &key) {
            return inputs.value(key);
          })) {
        chosen = choice;
        break;
      }
    }
    if (chosen.isEmpty())
      continue;
    // A phase fraction's value in the gas, the last phase: 1 for its own fraction, else 0
    if (const EffectiveCollection *phases = region->collection(QStringLiteral("phases")); phases && !phases->items.isEmpty())
      inputs.insert(QStringLiteral("gasFraction"), field.name == QStringLiteral("alpha.") + phases->itemNames().last() ? 1 : 0);
    // A fraction's value where one phase flows in: 1 for that phase's (the input phase), else 0
    inputs.insert(QStringLiteral("phaseFraction"), field.name == inputs.value(QStringLiteral("phase")).toString() ? 1 : 0);
    const QString fieldPrefix = prefix + QLatin1Char('/') + field.name;
    setup.values.removeWithin(fieldPrefix);
    const QString bc = chosen.value(QStringLiteral("bc")).toString();
    // The role's default follows the region's options, so it is left unset
    if (bc == QLatin1String("@roleDefault"))
      continue;
    setup.values.set(fieldPrefix + QStringLiteral("/type"), bc);
    const QJsonObject params = chosen.value(QStringLiteral("params")).toObject();
    for (auto it = params.begin(); it != params.end(); ++it)
      setup.values.set(fieldPrefix + QLatin1Char('/') + it.key(), fill(it.value()));
  }
  return {};
}
