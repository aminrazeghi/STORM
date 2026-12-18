// PhysicsSetup's views for the setup panels: a region as one structure, the numerics
// as the solver generates them, materials, and the run controls. Each value comes with
// the catalog's description of it (label, type, unit, choices) and its scope path, so
// the panels draw a ParameterField from it and write back with setValue.

#include "WriteSettings.h"
#include "PhysicsSetup.h"

#include "../ProjectManager.h"
#include "FieldSymbols.h"
#include "solvers/BlueprintInterpreter.h"
#include "solvers/ICaseLayout.h"
#include "solvers/NumericsOverrides.h"
#include "solvers/catalog/Catalog.h"
#include "solvers/modules/SolidEnergyModule.h"
#include "solvers/scope/Parameters.h"
#include "solvers/scope/ScopePath.h"

#include <QJsonArray>
#include <QRegularExpression>

#include <algorithm>
#include <functional>

namespace {

const QString kInitialization = QStringLiteral("initialization");

// A parameter of a catalog, with its value and where to write it
QVariantMap parameter(const QJsonObject &spec, const QJsonValue &value, const QString &path) {
  QVariantMap map = spec.toVariantMap();
  map.insert(QStringLiteral("value"), value.isUndefined() ? spec.value(QStringLiteral("default")).toVariant() : value.toVariant());
  map.insert(QStringLiteral("path"), path);
  return map;
}

QVariantList parameters(const QJsonArray &specs, const QJsonObject &values, const QString &prefix) {
  QVariantList list;
  for (const QJsonValue &specValue : specs) {
    const QJsonObject spec = specValue.toObject();
    const QString key = spec.value(QStringLiteral("key")).toString();
    list.append(parameter(spec, values.value(key), prefix + QLatin1Char('/') + key));
  }
  return list;
}

// A value as the panels show it: a JSON value, or the text of a generated entry
QVariant entryValue(const QString &text) {
  bool number = false;
  const double value = text.toDouble(&number);
  if (number)
    return value;
  if (text == QLatin1String("yes") || text == QLatin1String("true") || text == QLatin1String("on"))
    return true;
  if (text == QLatin1String("no") || text == QLatin1String("false") || text == QLatin1String("off"))
    return false;
  return text;
}

QVariantList options(const QJsonArray &array, const QString &field, bool steady) {
  QVariantList list;
  for (const QJsonValue &value : array) {
    const QJsonObject option = value.toObject();
    const QString time = option.value(QStringLiteral("time")).toString();
    if (!time.isEmpty() && time != (steady ? QLatin1String("steady") : QLatin1String("transient")))
      continue;
    QString text = option.value(QStringLiteral("value")).toString();
    text.replace(QStringLiteral("${field}"), field);
    list.append(QVariantMap{{QStringLiteral("value"), text}, {QStringLiteral("label"), option.value(QStringLiteral("label"))}});
  }
  return list;
}

// A condition's name for people: its label in bcTypes.json, or its name split into words
QString bcLabel(const Catalog &catalog, const QString &type) {
  const QString label = catalog.bcType(type).value(QStringLiteral("label")).toString();
  if (!label.isEmpty())
    return label;
  QString words = type.section(QStringLiteral("::"), -1);
  words.replace(QRegularExpression(QStringLiteral("([a-z])([A-Z])")), QStringLiteral("\\1 \\2"));
  if (!words.isEmpty())
    words[0] = words[0].toUpper();
  return words;
}

} // namespace

QString PhysicsSetup::addonReason(const QString &addonId, const EffectiveRegion &region) const {
  const SolverDefinition *definition = m_registry.definition(solver());
  if (!definition)
    return QStringLiteral("no solver is chosen.");
  return BlueprintInterpreter::addonUnavailableReason(m_registry.catalog(), m_registry.catalog().addon(addonId), *definition, region,
                                                      m_adapter.get());
}

QVariantList PhysicsSetup::phaseList() const {
  // Apart from each other and from the starter materials' water and air
  static const QStringList kPalette = {QStringLiteral("#e0a030"), QStringLiteral("#9aa3ad"), QStringLiteral("#3fae6a"),
                                       QStringLiteral("#9a6fd0"), QStringLiteral("#d0534f"), QStringLiteral("#4fc3c8")};
  QVariantList list;
  if (!hasSolver())
    return list;
  const EffectiveCase effective = this->effective();
  for (const EffectiveRegion &region : effective.regions) {
    const EffectiveCollection *phases = region.collection(QStringLiteral("phases"));
    if (!phases || phases->items.size() < 2)
      continue;
    QStringList own;
    int next = 0;
    for (const EffectiveItem &item : phases->items) {
      QString colour;
      for (const QString &kind : {QStringLiteral("incompressibleFluid"), QStringLiteral("thermoFluid")}) {
        if (colour.isEmpty())
          colour = m_registry.catalog().material(item.materialName, kind).value(QStringLiteral("colour")).toString();
      }
      // The palette's next colour no phase has, or its next at all once every one is taken
      for (int tries = 0; (colour.isEmpty() || own.contains(colour)) && tries < kPalette.size(); ++tries)
        colour = kPalette.at(next++ % kPalette.size());
      if (own.contains(colour))
        colour = kPalette.at(next++ % kPalette.size());
      own << colour;
      const QString fraction = QStringLiteral("alpha.") + item.name;
      list.append(QVariantMap{{QStringLiteral("name"), item.name},
                              {QStringLiteral("fraction"), fraction},
                              // interFoam's second phase has no field: 1 minus the first's
                              {QStringLiteral("solved"), region.hasField(fraction)},
                              {QStringLiteral("colour"), colour}});
    }
    // The first region with phases: volume of fluid has one
    break;
  }
  return list;
}

QVariantMap PhysicsSetup::phaseColours() const {
  QVariantMap colours;
  const QVariantList phases = phaseList();
  for (int i = 0; i < phases.size(); ++i) {
    const QVariantMap phase = phases.at(i).toMap();
    if (!phase.value(QStringLiteral("solved")).toBool())
      continue;
    // interFoam's second phase, or multiphaseInterFoam's last, is what the rest is
    const int rest = i == phases.size() - 1 ? 0 : int(phases.size()) - 1;
    colours.insert(phase.value(QStringLiteral("fraction")).toString(),
                   QVariantList{phases.at(rest).toMap().value(QStringLiteral("colour")), phase.value(QStringLiteral("colour"))});
  }
  return colours;
}

QVariantMap PhysicsSetup::regionView(const QString &name) const {
  const CaseSetup &setup = m_project->caseModel().setup;
  const SolverDefinition *definition = m_registry.definition(solver());
  if (setup.tree.regions.isEmpty() || !definition)
    return {};
  const QString regionName = regionOrCurrent(name);
  const EffectiveCase found = effective();
  const EffectiveRegion *region = found.region(regionName);
  if (!region)
    return {};
  const Catalog &catalog = m_registry.catalog();
  const QString regionPath = ScopePath::region(region->name);
  const double materialRho = region->material.value(QStringLiteral("rho")).toDouble(1);

  // What a phase parameter offers: each phase by name, its value the phase's fraction
  // (alpha.<phase>); solvedOnly leaves out interFoam's second, which has no field. A value
  // not offered (the first fraction by default, ${firstFraction}) shows as the first
  const auto withPhaseChoices = [&](QVariantMap &param) {
    if (param.value(QStringLiteral("type")).toString() != QLatin1String("phase"))
      return;
    QVariantList choices;
    if (const EffectiveCollection *phases = region->collection(QStringLiteral("phases"))) {
      const bool solvedOnly = param.value(QStringLiteral("solvedOnly")).toBool();
      for (const EffectiveItem &item : phases->items) {
        const QString fraction = QStringLiteral("alpha.") + item.name;
        if (!solvedOnly || region->hasField(fraction))
          choices.append(QVariantMap{{QStringLiteral("value"), fraction}, {QStringLiteral("label"), item.name}});
      }
    }
    param.insert(QStringLiteral("choices"), choices);
    const QString value = param.value(QStringLiteral("value")).toString();
    const bool offered = std::any_of(choices.cbegin(), choices.cend(),
                                     [&](const QVariant &choice) { return choice.toMap().value(QStringLiteral("value")).toString() == value; });
    if (!offered && !choices.isEmpty())
      param.insert(QStringLiteral("value"), choices.first().toMap().value(QStringLiteral("value")));
  };

  // Each module's options, enums narrowed to what the solver supports
  QVariantList moduleOptions;
  for (const QString &module : region->modules) {
    for (const QJsonValue &optionValue : catalog.module(module).value(QStringLiteral("options")).toArray()) {
      QJsonObject option = optionValue.toObject();
      const QString key = option.value(QStringLiteral("key")).toString();
      if (option.contains(QStringLiteral("filterBySolverTag"))) {
        const QStringList allowed = allowedModels(*definition, module);
        QJsonArray narrowed;
        for (const QJsonValue &entry : option.value(QStringLiteral("enum")).toArray()) {
          if (allowed.contains(entry.toObject().value(QStringLiteral("value")).toString()))
            narrowed.append(entry);
        }
        option.insert(QStringLiteral("enum"), narrowed);
      }
      QVariantMap map = parameter(option, region->option(module, key), ScopePath::moduleOption(region->name, module, key));
      map.insert(QStringLiteral("module"), module);
      withPhaseChoices(map);
      moduleOptions.append(map);
    }
  }

  // The material, and what its kind has, less what the options chosen do not read (a
  // perfect gas has no reference density): enum values' materialProperties
  QSet<QString> unread;
  QSet<QString> readByChoice;
  for (const QString &module : region->modules) {
    for (const QJsonValue &optionValue : catalog.module(module).value(QStringLiteral("options")).toArray()) {
      const QJsonObject option = optionValue.toObject();
      const QString chosen = region->option(module, option.value(QStringLiteral("key")).toString()).toString();
      QSet<QString> read;
      bool listed = false;
      for (const QJsonValue &entryValue : option.value(QStringLiteral("enum")).toArray()) {
        const QJsonObject entry = entryValue.toObject();
        if (!entry.contains(QStringLiteral("materialProperties")))
          continue;
        listed = true;
        for (const QJsonValue &key : entry.value(QStringLiteral("materialProperties")).toArray()) {
          if (entry.value(QStringLiteral("value")).toString() == chosen)
            read.insert(key.toString());
          else
            unread.insert(key.toString());
        }
      }
      if (listed)
        unread.subtract(read);
      readByChoice.unite(read);
    }
  }
  QVariantList properties;
  for (const QJsonValue &spec : catalog.materialKind(region->materialKind).value(QStringLiteral("properties")).toArray()) {
    const QJsonObject property = spec.toObject();
    const QString key = property.value(QStringLiteral("key")).toString();
    // An optional property (a viscosity model's) only where a choice reads it
    if (unread.contains(key) || (property.value(QStringLiteral("optional")).toBool() && !readByChoice.contains(key)))
      continue;
    properties.append(parameter(property, region->material.value(key), regionPath + QStringLiteral("/material/") + key));
  }
  const bool userMaterial = setup.material(region->materialName) != nullptr;

  QVariantList fields;
  for (const EffectiveField &field : region->fields) {
    fields.append(QVariantMap{{QStringLiteral("name"), field.name},
                              {QStringLiteral("symbol"), fieldSymbol(field.name)},
                              {QStringLiteral("derived"), field.spec.value(QStringLiteral("derived")).toBool()},
                              // The field the solver starts this one from, if any (p_rgh from p)
                              {QStringLiteral("initialFrom"), field.spec.value(QStringLiteral("initialFrom")).toString()},
                              {QStringLiteral("id"), field.id},
                              {QStringLiteral("label"), field.spec.value(QStringLiteral("label")).toString()},
                              {QStringLiteral("unit"), field.spec.value(QStringLiteral("unit")).toString()},
                              {QStringLiteral("kind"), field.kind()},
                              {QStringLiteral("value"), field.internal.toVariant()},
                              {QStringLiteral("path"), regionPath + QStringLiteral("/initialFields/") + field.name}});
  }

  QVariantList patches;
  for (const EffectivePatch &patch : region->patches) {
    const QString patchPath = ScopePath::patch(region->name, patch.name);
    QVariantList conditions;
    // In the order the region has its fields: U, p, then turbulence, ...
    QStringList order;
    for (const EffectiveField &field : region->fields)
      order << field.name;
    QStringList names = patch.bcs.keys();
    std::sort(names.begin(), names.end(), [&](const QString &a, const QString &b) { return order.indexOf(a) < order.indexOf(b); });
    for (const QString &name : std::as_const(names)) {
      const EffectiveBc &bc = patch.bcs[name];
      const QJsonObject bcType = catalog.bcType(bc.type);
      const EffectiveField *field = region->field(name);
      const auto it = patch.bcs.constFind(name);
      // Each condition it may take, by its name in bcTypes.json
      QVariantList choices;
      for (const QString &type : (bc.allowed.isEmpty() ? QStringList{bc.type} : bc.allowed))
        choices.append(QVariantMap{{QStringLiteral("value"), type}, {QStringLiteral("label"), bcLabel(catalog, type)}});
      // A value of the field itself is in the field's unit: [m²/s²] for k
      const QString unit = field ? field->spec.value(QStringLiteral("unit")).toString() : QString();
      QVariantList params =
          parameters(bcType.value(QStringLiteral("parameters")).toArray(), bc.params, patchPath + QLatin1Char('/') + it.key());
      for (QVariant &param : params) {
        QVariantMap map = param.toMap();
        const QString type = map.value(QStringLiteral("type")).toString();
        // A function1 with a unit of its own (a flow rate) is a number whatever the field
        // is; without one it is a value of the field, a vector of U
        if (type == QLatin1String("function1") && map.contains(QStringLiteral("unit")))
          map.insert(QStringLiteral("scalar"), true);
        if ((type == QLatin1String("fieldValue") || type == QLatin1String("function1")) && !map.contains(QStringLiteral("unit")))
          map.insert(QStringLiteral("unit"), unit);
        param = map;
      }
      conditions.append(QVariantMap{
          {QStringLiteral("field"), it.key()},
          {QStringLiteral("symbol"), fieldSymbol(it.key())},
          {QStringLiteral("derived"), field && field->spec.value(QStringLiteral("derived")).toBool()},
          {QStringLiteral("group"), field ? field->spec.value(QStringLiteral("group")).toString(QStringLiteral("flow")) : QStringLiteral("flow")},
          {QStringLiteral("label"), field ? field->spec.value(QStringLiteral("label")).toString() : QString()},
          {QStringLiteral("typeLabel"), bcLabel(catalog, bc.type)},
          {QStringLiteral("choices"), choices},
          {QStringLiteral("unit"), unit},
          {QStringLiteral("kind"), field ? field->kind() : QString()},
          {QStringLiteral("type"), bc.type},
          {QStringLiteral("typePath"), patchPath + QLatin1Char('/') + it.key() + QStringLiteral("/type")},
          {QStringLiteral("allowed"), bc.allowed},
          {QStringLiteral("editable"), bc.editable},
          {QStringLiteral("params"), params}});
    }
    patches.append(QVariantMap{{QStringLiteral("name"), patch.name},
                               {QStringLiteral("path"), patchPath},
                               {QStringLiteral("role"), patch.role},
                               {QStringLiteral("preset"), setup.values.value(patchPath + QStringLiteral("/preset/kind")).toString()},
                               {QStringLiteral("conditions"), conditions}});
  }

  // Each preset with its inputs' defaults for this region's fields: an absolute pressure
  // where p_rgh is absolute
  QVariantList presets;
  const QStringList presetIds = catalog.presetIds();
  const BlueprintInterpreter interpreter(catalog, m_adapter.get());
  for (const QString &id : presetIds) {
    const QJsonObject preset = catalog.preset(id);
    // A fluid's inlets and walls, a solid's temperatures, heat fluxes where T takes them
    if (!interpreter.presetFits(id, region))
      continue;
    const QJsonObject defaults = interpreter.presetInputDefaults(id, region);
    QJsonArray inputs;
    for (const QJsonValue &inputValue : preset.value(QStringLiteral("inputs")).toArray()) {
      QJsonObject input = inputValue.toObject();
      input.insert(QStringLiteral("default"), defaults.value(input.value(QStringLiteral("key")).toString()));
      QVariantMap shown = input.toVariantMap();
      shown.insert(QStringLiteral("value"), shown.value(QStringLiteral("default")));
      withPhaseChoices(shown);
      shown.insert(QStringLiteral("default"), shown.value(QStringLiteral("value")));
      shown.remove(QStringLiteral("value"));
      inputs.append(QJsonObject::fromVariantMap(shown));
    }
    presets.append(QVariantMap{{QStringLiteral("id"), id},
                               {QStringLiteral("label"), preset.value(QStringLiteral("label")).toString()},
                               {QStringLiteral("role"), preset.value(QStringLiteral("role")).toString()},
                               {QStringLiteral("inputs"), inputs.toVariantList()}});
  }

  // Collections such as phases, with their items' materials
  QVariantList collections;
  for (const EffectiveCollection &collection : region->collections) {
    if (collection.name.startsWith(QLatin1String("addons.")) || collection.name == kInitialization)
      continue;
    // Each item's fraction field, if it has one (alpha.<phase>): interFoam solves only
    // the first phase's, the second being 1 - it; multiphaseInterFoam solves each
    const Blueprint::CollectionSpec *spec = definition->blueprint.collection(collection.name);
    QVariantList items;
    QString solvedFraction;
    for (const EffectiveItem &item : collection.items) {
      QString fraction;
      for (const EffectiveField &field : region->fields) {
        if (field.item == item.name && field.spec.value(QStringLiteral("scope")).toString() == QLatin1String("phase"))
          fraction = field.name;
      }
      if (solvedFraction.isEmpty())
        solvedFraction = fraction;
      // Its settings but the material (a phase's viscosity model), enums narrowed to what
      // the solver supports, and its material's properties those settings read
      const QString itemPath = ScopePath::item(region->name, collection.name, item.name);
      QVariantList itemOptions;
      QSet<QString> itemUnread;
      QSet<QString> itemRead;
      for (const QJsonValue &paramValue : spec ? catalog.itemSchema(spec->itemSchemaRef) : QJsonArray()) {
        QJsonObject param = paramValue.toObject();
        const QString key = param.value(QStringLiteral("key")).toString();
        if (key == QLatin1String("material"))
          continue;
        const QString chosen = item.values.value(key).toString();
        QSet<QString> read;
        QJsonArray narrowed;
        const QStringList tags = supportedTags(*definition, param.value(QStringLiteral("filterBySolverTag")).toString());
        for (const QJsonValue &entryValue : param.value(QStringLiteral("enum")).toArray()) {
          const QJsonObject entry = entryValue.toObject();
          for (const QJsonValue &property : entry.value(QStringLiteral("materialProperties")).toArray())
            (entry.value(QStringLiteral("value")).toString() == chosen ? read : itemUnread).insert(property.toString());
          if (!param.contains(QStringLiteral("filterBySolverTag")) || tags.contains(entry.value(QStringLiteral("tag")).toString()))
            narrowed.append(entry);
        }
        itemUnread.subtract(read);
        itemRead.unite(read);
        if (param.contains(QStringLiteral("enum")))
          param.insert(QStringLiteral("enum"), narrowed);
        // An option with one choice is not one
        if (param.contains(QStringLiteral("enum")) && narrowed.size() < 2)
          continue;
        itemOptions.append(parameter(param, item.values.value(key), itemPath + QLatin1Char('/') + key));
      }
      QVariantList itemProperties;
      if (spec) {
        for (const QJsonValue &propertyValue : catalog.materialKind(spec->materialKind).value(QStringLiteral("properties")).toArray()) {
          const QJsonObject property = propertyValue.toObject();
          const QString key = property.value(QStringLiteral("key")).toString();
          if (!itemUnread.contains(key) && (!property.value(QStringLiteral("optional")).toBool() || itemRead.contains(key)))
            itemProperties.append(parameter(property, item.material.value(key), itemPath + QStringLiteral("/material/") + key));
        }
      }
      items.append(QVariantMap{{QStringLiteral("name"), item.name},
                               {QStringLiteral("path"), itemPath},
                               {QStringLiteral("options"), itemOptions},
                               {QStringLiteral("properties"), itemProperties},
                               {QStringLiteral("userMaterial"), setup.material(item.materialName) != nullptr},
                               {QStringLiteral("material"), item.materialName},
                               {QStringLiteral("fraction"), fraction},
                               // A phase without its own field: 1 minus the others'
                               {QStringLiteral("complementOf"), fraction.isEmpty() ? solvedFraction : QString()},
                               {QStringLiteral("values"), item.values.toVariantMap()}});
    }
    QVariantList pairs;
    for (auto it = collection.pairs.cbegin(); it != collection.pairs.cend(); ++it)
      pairs.append(QVariantMap{{QStringLiteral("pair"), it.key()},
                               {QStringLiteral("path"), regionPath + QStringLiteral("/pairs/") + collection.name + QLatin1Char('/') + it.key()},
                               {QStringLiteral("values"), it.value().toVariantMap()}});
    collections.append(QVariantMap{{QStringLiteral("name"), collection.name},
                                   {QStringLiteral("path"), regionPath + QLatin1Char('/') + collection.name},
                                   {QStringLiteral("min"), spec ? spec->min : 0},
                                   // -1 for no limit
                                   {QStringLiteral("max"), spec && spec->max != Blueprint::kUnlimited ? spec->max : -1},
                                   {QStringLiteral("materialKind"), spec ? spec->materialKind : QString()},
                                   {QStringLiteral("items"), items},
                                   {QStringLiteral("pairs"), pairs}});
  }

  // What a patch, field, or monitor parameter offers: the region's patches, its fields by
  // kind (shown with Greek letters), and the monitors another can average
  QVariantList patchChoices;
  for (const EffectivePatch &patch : region->patches)
    patchChoices.append(QVariantMap{{QStringLiteral("value"), patch.name}, {QStringLiteral("label"), patch.name}});
  const auto fieldChoices = [&](const QJsonObject &spec) {
    QVariantList choices;
    const QJsonArray kinds = spec.value(QStringLiteral("fieldKinds")).toArray();
    for (const EffectiveField &field : region->fields) {
      if (kinds.isEmpty() || kinds.contains(QJsonValue(field.kind())))
        choices.append(QVariantMap{{QStringLiteral("value"), field.name},
                                   {QStringLiteral("label"), fieldSymbol(field.name)},
                                   {QStringLiteral("kind"), field.kind()},
                                   {QStringLiteral("unit"), field.spec.value(QStringLiteral("unit")).toString()}});
    }
    return choices;
  };
  const auto withChoices = [&](QVariantList params, const QString &self) {
    for (QVariant &paramValue : params) {
      QVariantMap param = paramValue.toMap();
      const QString type = param.value(QStringLiteral("type")).toString();
      if (type == QLatin1String("patch") || type == QLatin1String("patches"))
        param.insert(QStringLiteral("choices"), patchChoices);
      else if (type == QLatin1String("field") || type == QLatin1String("fields"))
        param.insert(QStringLiteral("choices"), fieldChoices(QJsonObject::fromVariantMap(param)));
      else if (type == QLatin1String("phase"))
        withPhaseChoices(param);
      else if (type == QLatin1String("monitor")) {
        QVariantList monitors;
        for (const EffectiveAddon &other : region->addons) {
          if (other.item != self && !catalog.addon(other.addon).value(QStringLiteral("monitor")).toObject().value(QStringLiteral("results")).toArray().isEmpty())
            monitors.append(QVariantMap{{QStringLiteral("value"), other.item},
                                        {QStringLiteral("label"), QStringLiteral("%1 (%2)").arg(other.item, catalog.addon(other.addon).value(QStringLiteral("label")).toString())}});
        }
        param.insert(QStringLiteral("choices"), monitors);
      }
      paramValue = param;
    }
    return params;
  };

  // Addons: monitors, Pa output, passive scalars, MRF; each instance with its settings
  QVariantMap addons;
  for (const QString &id : catalog.addonIds()) {
    const QJsonObject addon = catalog.addon(id);
    QVariantList instances;
    for (const EffectiveAddon &instance : region->addons) {
      if (instance.addon != id)
        continue;
      QJsonObject values = instance.params;
      // Shown resolved: a density left to the material is the material's
      for (auto it = values.begin(); it != values.end(); ++it) {
        if (it.value().toString() == QLatin1String("${materialRho}"))
          it.value() = materialRho;
      }
      instances.append(QVariantMap{
          {QStringLiteral("item"), instance.item},
          {QStringLiteral("path"), ScopePath::item(region->name, QStringLiteral("addons.") + id, instance.item)},
          {QStringLiteral("params"), withChoices(parameters(addon.value(QStringLiteral("params")).toArray(), values,
                                                            ScopePath::item(region->name, QStringLiteral("addons.") + id, instance.item)),
                                                 instance.item)}});
    }
    // An instance the solver cannot use is dormant, so not among the instances: listed
    // apart, as a monitor's card still shows why it is not written
    QStringList dormant;
    for (const RegionScope &scope : setup.tree.regions) {
      if (scope.name != region->name)
        continue;
      for (const QString &item : scope.items(QStringLiteral("addons.") + id)) {
        const bool used = std::any_of(region->addons.cbegin(), region->addons.cend(),
                                      [&](const EffectiveAddon &instance) { return instance.addon == id && instance.item == item; });
        if (!used)
          dormant << item;
      }
    }
    const QString reason = addonReason(id, *region);
    addons.insert(id, QVariantMap{{QStringLiteral("label"), addon.value(QStringLiteral("label")).toString()},
                                  {QStringLiteral("about"), addon.value(QStringLiteral("about")).toString()},
                                  {QStringLiteral("multiplicity"), addon.value(QStringLiteral("multiplicity")).toString()},
                                  {QStringLiteral("available"), reason.isEmpty()},
                                  {QStringLiteral("reason"), reason},
                                  {QStringLiteral("category"), addon.value(QStringLiteral("category")).toString()},
                                  {QStringLiteral("monitor"), addon.value(QStringLiteral("monitor")).toObject().toVariantMap()},
                                  {QStringLiteral("dormant"), dormant},
                                  {QStringLiteral("collection"), regionPath + QStringLiteral("/addons.") + id},
                                  {QStringLiteral("instances"), instances}});
  }

  // Each region's colour, as the view draws it: its main phase's (the largest fraction
  // there, a fraction it does not set at its starting value, an unsolved one 1 less the
  // others), else one of its own
  static const QStringList kRegionPalette = {QStringLiteral("#e0a030"), QStringLiteral("#3fae6a"), QStringLiteral("#9a6fd0"),
                                             QStringLiteral("#d0534f"), QStringLiteral("#4fc3c8"), QStringLiteral("#c8c04f")};
  const QVariantList phases = phaseList();
  QVariantList initialization;
  int ownColours = 0;
  for (const InitializationItem &item : region->initialization) {
    QVariantMap values;
    for (auto it = item.values.cbegin(); it != item.values.cend(); ++it)
      values.insert(it.key(), it.value().toVariant());
    QString mainPhase;
    QString colour;
    double largest = -1;
    double solvedSum = 0;
    int unsolved = -1;
    for (int i = 0; i < phases.size(); ++i) {
      const QVariantMap phase = phases.at(i).toMap();
      if (!phase.value(QStringLiteral("solved")).toBool()) {
        unsolved = i;
        continue;
      }
      const QString fraction = phase.value(QStringLiteral("fraction")).toString();
      double value = 0;
      if (item.values.contains(fraction))
        value = item.values.value(fraction).toDouble();
      else if (const EffectiveField *field = region->field(fraction))
        value = field->internal.toDouble();
      solvedSum += value;
      if (value > largest) {
        largest = value;
        mainPhase = phase.value(QStringLiteral("name")).toString();
        colour = phase.value(QStringLiteral("colour")).toString();
      }
    }
    if (unsolved >= 0 && 1.0 - solvedSum > largest) {
      const QVariantMap phase = phases.at(unsolved).toMap();
      mainPhase = phase.value(QStringLiteral("name")).toString();
      colour = phase.value(QStringLiteral("colour")).toString();
    }
    if (colour.isEmpty())
      colour = kRegionPalette.at(ownColours++ % kRegionPalette.size());
    initialization.append(QVariantMap{{QStringLiteral("name"), item.name},
                                      {QStringLiteral("path"), ScopePath::item(region->name, kInitialization, item.name)},
                                      {QStringLiteral("selector"), item.selector.toVariantMap()},
                                      {QStringLiteral("values"), values},
                                      {QStringLiteral("phase"), mainPhase},
                                      {QStringLiteral("colour"), colour}});
  }
  // Items the solver does not take stay listed, so they can be removed
  QStringList initializationItems;
  if (const RegionScope *scope = setup.tree.region(region->name))
    initializationItems = scope->items(kInitialization);

  const bool hasPressure = region->hasField(QStringLiteral("p")) || region->hasField(QStringLiteral("p_rgh"));
  const QJsonValue point = region->operating.value(QStringLiteral("pRefPoint"));
  const QVariantMap operating{
      {QStringLiteral("needsReference"), hasPressure && !region->fixesPressure()},
      {QStringLiteral("path"), regionPath + QStringLiteral("/operating")},
      {QStringLiteral("pRefCell"), region->operating.value(QStringLiteral("pRefCell")).toInt(0)},
      {QStringLiteral("pRefPoint"), point.isArray() ? point.toVariant() : QVariant()},
      {QStringLiteral("pRefValue"), region->operating.value(QStringLiteral("pRefValue")).toDouble(region->defaultPRefValue())}};

  QVariantList issues;
  for (const QVariant &issue : this->issues()) {
    if (issue.toMap().value(QStringLiteral("target")).toString().startsWith(regionPath) ||
        issue.toMap().value(QStringLiteral("target")).toString().isEmpty())
      issues.append(issue);
  }

  // Starting from potential flow (potentialFoam) before the solver, where one fits it
  QVariantMap flowInitialization;
  if (const auto instance = createSolver(); instance && instance->initSolver()) {
    const QJsonValue on = setup.values.value(QStringLiteral("case/run/initializeFlow"));
    const QJsonValue correctors = setup.values.value(QStringLiteral("case/run/potentialFlowCorrectors"));
    flowInitialization = {
        {QStringLiteral("solver"), instance->initSolver()->id},
        {QStringLiteral("path"), QStringLiteral("case/run/initializeFlow")},
        {QStringLiteral("value"), on.toBool(false)},
        {QStringLiteral("correctors"),
         QVariantMap{{QStringLiteral("key"), QStringLiteral("potentialFlowCorrectors")},
                     {QStringLiteral("label"), tr("Non-orthogonal correctors")},
                     {QStringLiteral("type"), QStringLiteral("integer")},
                     {QStringLiteral("min"), 0},
                     {QStringLiteral("max"), 100},
                     {QStringLiteral("path"), QStringLiteral("case/run/potentialFlowCorrectors")},
                     {QStringLiteral("description"),
                      tr("How many times potentialFoam solves the potential again for the mesh's non-orthogonality "
                         "(fvSolution's potentialFlow); a snappyHexMesh mesh wants several.")},
                     {QStringLiteral("value"), correctors.isUndefined() ? 10 : correctors.toInt()}}}};
  }

  return {{QStringLiteral("name"), region->name},
          {QStringLiteral("type"), region->type},
          {QStringLiteral("path"), regionPath},
          {QStringLiteral("modules"), region->modules},
          {QStringLiteral("options"), moduleOptions},
          {QStringLiteral("materialKind"), region->materialKind},
          // laplacianFoam's DT, from the material: 0 where it lacks a property
          {QStringLiteral("thermalDiffusivity"),
           region->hasModule(QStringLiteral("solidEnergy")) || region->hasModule(QStringLiteral("solidThermo"))
               ? SolidEnergyModule::thermalDiffusivity(region->material) : 0.0},
          {QStringLiteral("material"), QVariantMap{{QStringLiteral("name"), region->materialName},
                                                   {QStringLiteral("path"), regionPath + QStringLiteral("/material")},
                                                   {QStringLiteral("user"), userMaterial},
                                                   {QStringLiteral("properties"), properties}}},
          {QStringLiteral("fields"), fields},
          {QStringLiteral("patches"), patches},
          // A solid's patches are walls, or constraints
          {QStringLiteral("roles"), region->type == QLatin1String("solid")
                                        ? QStringList{QStringLiteral("wall")} + BlueprintInterpreter::constraintRoles()
                                        : BlueprintInterpreter::roles()},
          {QStringLiteral("presets"), presets},
          {QStringLiteral("collections"), collections},
          {QStringLiteral("addons"), addons},
          {QStringLiteral("initializationTool"), found.initializationTool},
          {QStringLiteral("initializationFields"), definition->blueprint.initializationFields},
          {QStringLiteral("initializationItems"), initializationItems},
          {QStringLiteral("initialization"), initialization},
          {QStringLiteral("operating"), operating},
          {QStringLiteral("flowInitialization"), flowInitialization},
          {QStringLiteral("issues"), issues}};
}

QVariantMap PhysicsSetup::numerics(const QString &name) const {
  const auto instance = createSolver();
  const CaseSetup &setup = m_project->caseModel().setup;
  if (!instance || setup.tree.regions.isEmpty())
    return {};
  const QString regionName = regionOrCurrent(name);
  const EffectiveCase found = instance->interpret(setup);
  if (!found.region(regionName))
    return {};
  DictBuilder builder;
  instance->preview(found, builder);
  const auto layout = ICaseLayout::create(found.layout);
  const DictFile *schemesFile = builder.find(layout->pathFor(CaseFile::fvSchemes(), regionName));
  const DictFile *solutionFile = builder.find(layout->pathFor(CaseFile::fvSolution(), regionName));
  if (!schemesFile || !solutionFile)
    return {};
  const QJsonObject catalog = m_registry.catalog().numerics();
  const QString prefix = ScopePath::region(regionName) + QStringLiteral("/numerics/");
  const bool steady = !m_registry.definition(solver())->isTransient();
  // An entry of a generated file, with its override path and whether it is overridden
  const auto entry = [&](const QString &file, const QStringList &dictionaries, const QString &key, const QString &text) {
    const QString path = prefix + NumericsOverrides::path(file, dictionaries, key);
    return QVariantMap{{QStringLiteral("key"), key},
                       {QStringLiteral("display"), fieldSymbol(key)},
                       {QStringLiteral("value"), entryValue(text)},
                       {QStringLiteral("text"), text},
                       {QStringLiteral("path"), path},
                       {QStringLiteral("overridden"), setup.values.contains(path)}};
  };

  // Discretization: each fvSchemes dictionary's entries and their choices
  QVariantList schemes;
  const QJsonObject kinds = catalog.value(QStringLiteral("schemes")).toObject();
  for (const DictNode::Entry &section : schemesFile->root.entries()) {
    if (!section.dict)
      continue;
    const QJsonObject kind = kinds.value(section.key).toObject();
    const QRegularExpression convection(kind.value(QStringLiteral("convection")).toString());
    QVariantList entries;
    for (const DictNode::Entry &term : section.dict->entries()) {
      if (term.dict || term.isList)
        continue;
      QVariantMap map = entry(QStringLiteral("fvSchemes"), {section.key}, term.key, term.value);
      QVariantList choices;
      if (term.key == QLatin1String("default") && section.key == QLatin1String("divSchemes")) {
        choices = {QVariantMap{{QStringLiteral("value"), QStringLiteral("none")}, {QStringLiteral("label"), QStringLiteral("None")}}};
      } else if (kind.contains(QStringLiteral("convection"))) {
        const QRegularExpressionMatch match = convection.match(term.key);
        const QString field = match.hasMatch() ? match.captured(match.lastCapturedIndex()) : QString();
        choices = options(kind.value(match.hasMatch() ? QStringLiteral("options") : QStringLiteral("other")).toArray(), field, steady);
        // Bounded in a steady case, as the tutorials have it
        if (match.hasMatch() && steady) {
          for (QVariant &choice : choices) {
            QVariantMap option = choice.toMap();
            option.insert(QStringLiteral("value"), QStringLiteral("bounded ") + option.value(QStringLiteral("value")).toString());
            choice = option;
          }
        }
        map.insert(QStringLiteral("convection"), match.hasMatch());
      } else {
        choices = options(kind.value(QStringLiteral("options")).toArray(), {}, steady);
      }
      map.insert(QStringLiteral("choices"), choices);
      entries.append(map);
    }
    schemes.append(QVariantMap{{QStringLiteral("section"), section.key},
                               {QStringLiteral("label"), kind.value(QStringLiteral("label")).toString(section.key)},
                               {QStringLiteral("entries"), entries}});
  }

  // Solution: each linear solver, as a preset and its tolerances
  const QJsonObject linear = catalog.value(QStringLiteral("linearSolvers")).toObject();
  const QRegularExpression symmetricFields(linear.value(QStringLiteral("symmetricFields")).toString());
  QVariantList solvers;
  if (const DictNode *node = solutionFile->root.child(QStringLiteral("solvers"))) {
    for (const DictNode::Entry &solverEntry : node->entries()) {
      if (!solverEntry.dict)
        continue;
      const bool symmetric = symmetricFields.match(solverEntry.key).hasMatch();
      const QJsonArray presets = linear.value(symmetric ? QStringLiteral("symmetric") : QStringLiteral("asymmetric")).toArray();
      // The preset whose entries the solver has
      QString presetId;
      for (const QJsonValue &presetValue : presets) {
        const QJsonObject presetEntries = presetValue.toObject().value(QStringLiteral("entries")).toObject();
        bool matches = true;
        for (auto it = presetEntries.begin(); it != presetEntries.end(); ++it)
          matches = matches && solverEntry.dict->value(it.key()) == it.value().toString();
        if (matches && presetId.isEmpty())
          presetId = presetValue.toObject().value(QStringLiteral("id")).toString();
      }
      QVariantList values;
      // A fraction's MULES controls show under Interface, not as the linear solver's
      QStringList interfaceKeys;
      if (solverEntry.key.startsWith(QLatin1String("\"alpha"))) {
        for (const QJsonValue &spec : catalog.value(QStringLiteral("interface")).toArray())
          interfaceKeys << spec.toObject().value(QStringLiteral("key")).toString();
      }
      for (const DictNode::Entry &setting : solverEntry.dict->entries()) {
        if (interfaceKeys.contains(setting.key))
          continue;
        if (!setting.dict && !setting.isList)
          values.append(entry(QStringLiteral("fvSolution"), {QStringLiteral("solvers"), solverEntry.key}, setting.key, setting.value));
      }
      solvers.append(QVariantMap{{QStringLiteral("key"), solverEntry.key},
                                 {QStringLiteral("display"), fieldSymbol(solverEntry.key)},
                                 {QStringLiteral("symmetric"), symmetric},
                                 {QStringLiteral("preset"), presetId},
                                 {QStringLiteral("presets"), presets.toVariantList()},
                                 {QStringLiteral("entries"), values}});
    }
  }

  // The algorithm's controls, its residuals, and the relaxation factors
  const QString algorithm = m_adapter->algorithmDict(m_registry.definition(solver())->algorithm);
  QVariantList controls;
  QVariantList residuals;
  const DictNode *block = solutionFile->root.child(algorithm);
  for (const QJsonValue &specValue : catalog.value(QStringLiteral("algorithms")).toObject().value(algorithm).toArray()) {
    const QJsonObject spec = specValue.toObject();
    const QString key = spec.value(QStringLiteral("key")).toString();
    const QString path = prefix + NumericsOverrides::path(QStringLiteral("fvSolution"), {algorithm}, key);
    QVariantMap map = spec.toVariantMap();
    const QString text = block ? block->value(key) : QString();
    // A control without a default is the solver's to have or not (SIMPLEC's consistent)
    if (text.isEmpty() && !spec.contains(QStringLiteral("default")))
      continue;
    map.insert(QStringLiteral("value"), text.isEmpty() ? spec.value(QStringLiteral("default")).toVariant() : entryValue(text));
    map.insert(QStringLiteral("path"), path);
    map.insert(QStringLiteral("overridden"), setup.values.contains(path));
    controls.append(map);
  }
  // Volume of fluid: the fraction solver's controls (MULES), those the solver writes
  QVariantList interfaceControls;
  if (const DictNode *solversNode = solutionFile->root.child(QStringLiteral("solvers"))) {
    for (const DictNode::Entry &solverEntry : solversNode->entries()) {
      if (!solverEntry.dict || !solverEntry.key.startsWith(QLatin1String("\"alpha")) || solverEntry.key.contains(QLatin1String("Final")))
        continue;
      for (const QJsonValue &specValue : catalog.value(QStringLiteral("interface")).toArray()) {
        const QJsonObject spec = specValue.toObject();
        const QString key = spec.value(QStringLiteral("key")).toString();
        const QString text = solverEntry.dict->value(key);
        if (text.isEmpty())
          continue;
        const QString path = prefix + NumericsOverrides::path(QStringLiteral("fvSolution"), {QStringLiteral("solvers"), solverEntry.key}, key);
        QVariantMap map = spec.toVariantMap();
        map.insert(QStringLiteral("value"), entryValue(text));
        map.insert(QStringLiteral("path"), path);
        map.insert(QStringLiteral("overridden"), setup.values.contains(path));
        interfaceControls.append(map);
      }
      break;
    }
  }
  if (const DictNode *residualNode = block ? block->child(QStringLiteral("residualControl")) : nullptr) {
    for (const DictNode::Entry &residual : residualNode->entries()) {
      if (!residual.dict)
        residuals.append(entry(QStringLiteral("fvSolution"), {algorithm, QStringLiteral("residualControl")}, residual.key, residual.value));
    }
  }
  QVariantList relaxation;
  if (const DictNode *factors = solutionFile->root.child(QStringLiteral("relaxationFactors"))) {
    for (const QString &kind : {QStringLiteral("fields"), QStringLiteral("equations")}) {
      if (const DictNode *node = factors->child(kind)) {
        for (const DictNode::Entry &factor : node->entries()) {
          if (factor.dict)
            continue;
          QVariantMap map = entry(QStringLiteral("fvSolution"), {QStringLiteral("relaxationFactors"), kind}, factor.key, factor.value);
          map.insert(QStringLiteral("kind"), kind);
          relaxation.append(map);
        }
      }
    }
  }

  // Advanced: every entry of both files, as text
  QVariantList advanced;
  const std::function<void(const DictNode &, const QString &, const QStringList &)> gather =
      [&](const DictNode &node, const QString &file, const QStringList &dictionaries) {
        for (const DictNode::Entry &item : node.entries()) {
          if (item.dict) {
            gather(*item.dict, file, dictionaries + QStringList{item.key});
          } else if (!item.isList) {
            QVariantMap map = entry(file, dictionaries, item.key, item.value);
            map.insert(QStringLiteral("file"), file);
            map.insert(QStringLiteral("dictionary"), dictionaries.join(QLatin1Char('/')));
            advanced.append(map);
          }
        }
      };
  gather(schemesFile->root, QStringLiteral("fvSchemes"), {});
  gather(solutionFile->root, QStringLiteral("fvSolution"), {});

  // Overrides that do not apply to this solver, kept dormant
  QStringList dormant;
  for (const QString &path : setup.values.paths(prefix.chopped(1))) {
    bool shown = false;
    for (const QVariant &item : std::as_const(advanced))
      shown = shown || item.toMap().value(QStringLiteral("path")).toString() == path;
    if (!shown && !setup.values.value(path).isNull())
      dormant << path.mid(prefix.size());
  }

  return {{QStringLiteral("region"), regionName},
          {QStringLiteral("steady"), steady},
          {QStringLiteral("algorithm"), algorithm},
          {QStringLiteral("controls"), controls},
          {QStringLiteral("interfaceControls"), interfaceControls},
          {QStringLiteral("schemes"), schemes},
          {QStringLiteral("solvers"), solvers},
          {QStringLiteral("residuals"), residuals},
          {QStringLiteral("relaxation"), relaxation},
          {QStringLiteral("advanced"), advanced},
          {QStringLiteral("dormant"), dormant}};
}

bool PhysicsSetup::setLinearSolver(const QString &regionName, const QString &key, const QString &presetId) {
  const QVariantMap view = numerics(regionName);
  for (const QVariant &solverValue : view.value(QStringLiteral("solvers")).toList()) {
    const QVariantMap solverMap = solverValue.toMap();
    if (solverMap.value(QStringLiteral("key")).toString() != key)
      continue;
    for (const QVariant &presetValue : solverMap.value(QStringLiteral("presets")).toList()) {
      const QVariantMap preset = presetValue.toMap();
      if (preset.value(QStringLiteral("id")).toString() != presetId)
        continue;
      CaseSetup setup = m_project->caseModel().setup;
      const QString base = ScopePath::region(view.value(QStringLiteral("region")).toString()) + QStringLiteral("/numerics/") +
                           NumericsOverrides::path(QStringLiteral("fvSolution"), {QStringLiteral("solvers")}, key);
      const QVariantMap entries = preset.value(QStringLiteral("entries")).toMap();
      // The preset's entries, and none of the others that choose a solver
      for (const QString &setting : {QStringLiteral("solver"), QStringLiteral("smoother"), QStringLiteral("preconditioner")})
        setup.values.set(base + QLatin1Char('/') + setting,
                         entries.contains(setting) ? QJsonValue(entries.value(setting).toString()) : QJsonValue(QJsonValue::Null));
      store(setup, false);
      return true;
    }
  }
  return false;
}

QVariantList PhysicsSetup::materials(const QString &kind) const {
  const CaseSetup &setup = m_project->caseModel().setup;
  const Catalog &catalog = m_registry.catalog();
  QVariantList list;
  for (const Material &material : setup.materials) {
    if (material.kind == kind)
      list.append(QVariantMap{{QStringLiteral("name"), material.name},
                              {QStringLiteral("user"), true},
                              {QStringLiteral("properties"), material.properties.toVariantMap()}});
  }
  // The database's, with what it says of each: its category (polymer melt, metal, ...),
  // the temperature its values are for, and where they come from
  for (const QString &name : catalog.materialNames(kind)) {
    if (setup.material(name))
      continue;
    const QJsonObject material = catalog.material(name, kind);
    list.append(QVariantMap{{QStringLiteral("name"), name},
                            {QStringLiteral("user"), false},
                            {QStringLiteral("category"), material.value(QStringLiteral("category")).toString()},
                            {QStringLiteral("T"), material.value(QStringLiteral("T")).toVariant()},
                            {QStringLiteral("note"), material.value(QStringLiteral("note")).toString()},
                            {QStringLiteral("source"), material.value(QStringLiteral("source")).toString()},
                            {QStringLiteral("properties"), material.value(QStringLiteral("properties")).toObject().toVariantMap()}});
  }
  return list;
}

QString PhysicsSetup::ownMaterial(CaseSetup &setup, const QString &ownerPath) const {
  const QString materialPath = ownerPath + QStringLiteral("/material");
  const EffectiveCase found = effective();
  const EffectiveRegion *region = found.region(ScopePath::split(ownerPath).value(1));
  if (!region)
    return {};
  QString kind = region->materialKind;
  QString current = setup.values.value(materialPath).toString();
  if (current.isEmpty())
    current = region->materialName;
  // A phase's material is of its collection's kind
  for (const EffectiveCollection &collection : region->collections) {
    for (const EffectiveItem &item : collection.items) {
      if (ScopePath::item(region->name, collection.name, item.name) == ownerPath) {
        current = item.materialName;
        kind = m_registry.definition(solver())->blueprint.collection(collection.name)
                   ? m_registry.definition(solver())->blueprint.collection(collection.name)->materialKind
                   : kind;
      }
    }
  }
  for (const Material &material : setup.materials) {
    if (material.name == current && material.kind == kind)
      return current;
  }
  // A starter material is copied into one of the user's, which then takes the value
  const QJsonObject properties = m_registry.catalog().material(current, kind).value(QStringLiteral("properties")).toObject();
  // "LDPE (custom)", then "LDPE (custom 2)": a database name may end in brackets already
  const QString base = current.isEmpty() ? QStringLiteral("Fluid") : current + QStringLiteral(" (custom)");
  QString name = base;
  for (int i = 2; setup.material(name); ++i)
    name = current.isEmpty() ? QStringLiteral("Fluid %1").arg(i) : current + QStringLiteral(" (custom %1)").arg(i);
  setup.materials.append({name, kind, properties});
  setup.values.set(materialPath, name);
  return name;
}

bool PhysicsSetup::setMaterialProperty(const QString &ownerPath, const QString &key, double value) {
  CaseSetup setup = m_project->caseModel().setup;
  const QString name = ownMaterial(setup, ownerPath);
  if (name.isEmpty())
    return false;
  const QString expressionKey = Parameters::materialKey(name, key);
  Parameters::setNumber(setup, expressionKey, value);
  // A number in place of an expression
  setup.values.setExpression(expressionKey, QString());
  store(setup, true);
  return true;
}

QVariantList PhysicsSetup::runControls() const {
  const auto instance = createSolver();
  if (!instance)
    return {};
  const SolverDefinition &definition = *m_registry.definition(solver());
  const bool steady = !definition.isTransient();
  const CaseSetup &setup = m_project->caseModel().setup;
  QVariantList list;
  const auto control = [&](const QString &key, const QString &label, const QString &unit, const QVariant &fallback,
                           const QString &type = QStringLiteral("number"), const QString &description = {}) {
    const QString path = QStringLiteral("case/time/") + key;
    const QJsonValue stored = setup.values.value(path);
    list.append(QVariantMap{{QStringLiteral("key"), key},
                            {QStringLiteral("label"), label},
                            {QStringLiteral("unit"), unit},
                            {QStringLiteral("type"), type},
                            {QStringLiteral("path"), path},
                            {QStringLiteral("description"), description},
                            {QStringLiteral("value"), stored.isUndefined() ? fallback : stored.toVariant()}});
  };
  if (steady) {
    control(QStringLiteral("endTime"), tr("Iterations"), {}, 2000, QStringLiteral("integer"));
    control(QStringLiteral("writeInterval"), tr("Write every"), tr("iterations"), 100, QStringLiteral("integer"));
  } else {
    control(QStringLiteral("endTime"), tr("End time"), QStringLiteral("s"), 1);
    // The time step the solver starts from and adjusts by the Courant number, or the one
    // it keeps throughout (icoFoam, pisoFoam), as the family writes controlDict
    const bool adjustable = definition.adjustableTimeStep();
    control(QStringLiteral("deltaT"), adjustable ? tr("Initial time step") : tr("Time step"), QStringLiteral("s"), 1e-3,
            QStringLiteral("number"),
            adjustable ? tr("The first step; %1 then adjusts it to keep the Courant number at most the maximum.").arg(definition.id)
                       : tr("%1 keeps this step throughout: choose it so the Courant number, which the log prints at each step, stays below 1.")
                             .arg(definition.id));
    control(QStringLiteral("writeInterval"), tr("Write every"), QStringLiteral("s"), 0.1);
    if (adjustable)
      control(QStringLiteral("maxCo"), tr("Maximum Courant number"), {}, 1);
    // Volume of fluid: the interface's own Courant number, which usually limits the step
    const EffectiveCase found = instance->interpret(setup);
    const bool vof = std::any_of(found.regions.cbegin(), found.regions.cend(),
                                 [](const EffectiveRegion &region) { return region.hasModule(QStringLiteral("vof")); });
    if (vof && adjustable) {
      control(QStringLiteral("maxAlphaCo"), tr("Maximum interface Courant number"), {}, 1, QStringLiteral("number"),
              tr("How far the free surface may move in one step, in cells: the step shrinks to keep it at most this. 1 as damBreak has it; "
                 "0.5 or less keeps a sharp interface where it moves fast."));
      control(QStringLiteral("maxDeltaT"), tr("Largest time step"), QStringLiteral("s"), 1, QStringLiteral("number"),
              tr("The step never grows past this, however slow the flow."));
    }
  }
  return list;
}

QVariantList PhysicsSetup::writeSettings(bool defaults) const {
  if (defaults)
    return WriteSettings::view([](const QString &) { return QJsonValue(QJsonValue::Undefined); });
  return WriteSettings::view(WriteSettings::lookupIn(m_project->caseModel().setup.values));
}

QString PhysicsSetup::symbol(const QString &name) const { return fieldSymbol(name); }
