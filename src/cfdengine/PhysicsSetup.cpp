#include "PhysicsSetup.h"

#include "../ProjectManager.h"
#include "InitializationSurfaces.h"
#include "VoFChecks.h"
#include "solvers/BlueprintInterpreter.h"
#include "solvers/Selector.h"
#include "solvers/catalog/Catalog.h"
#include "solvers/scope/Parameters.h"
#include "solvers/ParameterReferences.h"
#include "solvers/scope/ScopePath.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <cmath>
#include <functional>

namespace {

// "adjustable" or "fixed" for a transient solver, empty for a steady one
QString timeStepKind(const SolverDefinition &definition) {
  if (!definition.isTransient())
    return {};
  return definition.adjustableTimeStep() ? QStringLiteral("adjustable") : QStringLiteral("fixed");
}

QVariantMap tagMap(const QMap<QString, QStringList> &tags) {
  QVariantMap map;
  for (auto it = tags.cbegin(); it != tags.cend(); ++it)
    map.insert(it.key(), it.value());
  return map;
}

QString commandLine(const Command &command) {
  return (QStringList{command.program} + command.arguments).join(QLatin1Char(' '));
}

QString severityName(Issue::Severity severity) {
  switch (severity) {
  case Issue::Severity::Error: return QStringLiteral("error");
  case Issue::Severity::Warning: return QStringLiteral("warning");
  case Issue::Severity::Info: return QStringLiteral("info");
  }
  return {};
}

bool isWord(const QString &name) {
  static const QRegularExpression kWord(QStringLiteral(R"(^[A-Za-z_][A-Za-z0-9_]*$)"));
  return kWord.match(name).hasMatch();
}

// The first material of the catalog's starter set of this kind, for a region or item
// that has none yet
QString starterMaterial(const Catalog &catalog, const QString &kind) {
  return catalog.materialNames(kind).value(0);
}

} // namespace

PhysicsSetup::PhysicsSetup(ProjectManager *project, QObject *parent)
    : QObject(parent), m_project(project), m_adapter(IForkAdapter::create(FoamEnvironment::Variant::Esi)) {
  m_registry.setForkAdapter(m_adapter.get());
  // First, so whatever reads them after a change works them out again
  connect(this, &PhysicsSetup::regionChanged, this, &PhysicsSetup::forgetExpressions);
  connect(m_project, &ProjectManager::solverChanged, this, &PhysicsSetup::forgetExpressions);
  connect(m_project, &ProjectManager::solverChanged, this, &PhysicsSetup::solverChanged);
  connect(m_project, &ProjectManager::projectOpened, this, &PhysicsSetup::regionChanged);
  connect(m_project, &ProjectManager::expressionsChanged, this, &PhysicsSetup::regionChanged);
}

void PhysicsSetup::setInstallation(const QString &path) {
  FoamEnvironment::Variant variant = FoamEnvironment::Variant::Esi;
  QVersionNumber version;
  if (!FoamEnvironment::peekRelease(path, variant, version)) {
    variant = FoamEnvironment::Variant::Esi;
    version = {};
  }
  if (m_adapter->forkKey() == IForkAdapter::create(variant, version)->forkKey() && m_adapter->version() == version)
    return;
  m_adapter = IForkAdapter::create(variant, version);
  m_registry.setForkAdapter(m_adapter.get());
  emit regionChanged();
}

QVariantList PhysicsSetup::facets() const {
  QVariantList list;
  for (const SolverRegistry::Facet &facet : m_registry.facets()) {
    if (!facet.narrows)
      continue;
    list.append(QVariantMap{{QStringLiteral("id"), facet.id},
                            {QStringLiteral("label"), facet.label},
                            {QStringLiteral("multi"), facet.multi},
                            {QStringLiteral("values"), facet.values}});
  }
  return list;
}

QVariantList PhysicsSetup::solvers() const {
  QVariantList list;
  for (const SolverDefinition &definition : m_registry.definitions()) {
    list.append(QVariantMap{{QStringLiteral("id"), definition.id},
                            {QStringLiteral("displayName"), definition.displayName},
                            {QStringLiteral("family"), definition.family},
                            {QStringLiteral("algorithm"), definition.algorithm},
                            {QStringLiteral("tags"), tagMap(definition.tags)},
                            {QStringLiteral("hidden"), definition.hidden},
                            {QStringLiteral("timeStep"), timeStepKind(definition)},
                            {QStringLiteral("role"), definition.role},
                            {QStringLiteral("tier"), definition.tier}});
  }
  return list;
}

QString PhysicsSetup::solver() const { return m_project->solver(); }

bool PhysicsSetup::hasSolver() const { return m_registry.definition(solver()) != nullptr; }

std::unique_ptr<ISolver> PhysicsSetup::createSolver() const { return m_registry.createSolver(solver(), *m_adapter); }

EffectiveCase PhysicsSetup::effective() const {
  const auto instance = createSolver();
  if (!instance)
    return {};
  EffectiveCase found = instance->interpret(m_project->caseModel().setup);
  // The case outlives the solver made for it: its definition is the registry's, not the
  // copy the solver held
  found.solver = m_registry.definition(solver());
  return found;
}

QStringList PhysicsSetup::supportedTags(const SolverDefinition &definition, const QString &facet) const {
  QStringList tags = definition.tags.value(facet);
  for (const QString &tag : definition.limited.value(facet)) {
    if (m_adapter->supports(definition.limitedFeature(facet, tag)))
      tags << tag;
  }
  return tags;
}

QStringList PhysicsSetup::allowedModels(const SolverDefinition &definition, const QString &module) const {
  if (!definition.modules().contains(module))
    return {};
  const QJsonObject option = m_registry.catalog().module(module).value(QStringLiteral("options")).toArray().first().toObject();
  const QStringList tags = supportedTags(definition, option.value(QStringLiteral("filterBySolverTag")).toString());
  QStringList models;
  for (const QJsonValue &entry : option.value(QStringLiteral("enum")).toArray()) {
    if (tags.contains(entry.toObject().value(QStringLiteral("tag")).toString()))
      models << entry.toObject().value(QStringLiteral("value")).toString();
  }
  return models;
}

QVariantMap PhysicsSetup::solverInfo() const {
  const SolverDefinition *definition = m_registry.definition(solver());
  if (!definition)
    return {};
  const auto instance = createSolver();
  const CaseSetup &setup = m_project->caseModel().setup;
  const EffectiveCase effective = instance->interpret(setup);

  QVariantList fields;
  for (const EffectiveRegion &region : effective.regions)
    fields.append(QVariantMap{{QStringLiteral("region"), region.name}, {QStringLiteral("fields"), region.fieldNames()}});

  QStringList steps;
  for (const Command &command : instance->runSteps(effective))
    steps << commandLine(command);

  // What generating its case would stop at, on a case shaped for the solver, so a
  // missing mesh, material, or phase does not hide it
  CaseSetup probe = setup;
  const Catalog &catalog = m_registry.catalog();
  const Blueprint &blueprint = definition->blueprint;
  if (blueprint.layout == QLatin1String("multiRegion") && probe.tree.regions.size() < 2)
    probe.tree.regions.append(RegionScope{QStringLiteral("solid"), QStringLiteral("solid"), {}, {}});
  for (RegionScope &region : probe.tree.regions) {
    if (region.patches.isEmpty()) {
      region.patches = {QStringLiteral("inlet"), QStringLiteral("outlet"), QStringLiteral("wall")};
      for (const QString &patch : region.patches) {
        const QString role = region.type == QLatin1String("solid") ? QStringLiteral("wall") : patch;
        probe.values.set(ScopePath::patch(region.name, patch) + QStringLiteral("/role"), role);
      }
    }
    const Blueprint::RegionSpec *spec = blueprint.region(region.type);
    if (spec && !spec->materialKind.isEmpty())
      probe.values.set(ScopePath::region(region.name) + QStringLiteral("/material"), starterMaterial(catalog, spec->materialKind));
    for (const Blueprint::CollectionSpec &collection : blueprint.collections) {
      const QStringList names = catalog.materialNames(collection.materialKind);
      QStringList &items = region.collections[collection.name];
      for (int i = items.size(); i < qMax(collection.min, 0); ++i) {
        const QString material = names.value(i % qMax(1, int(names.size())));
        const QString item = material.isEmpty() ? QStringLiteral("item%1").arg(i) : material.toLower();
        items << item;
        probe.values.set(ScopePath::item(region.name, collection.name, item) + QStringLiteral("/material"), material);
      }
    }
  }
  QStringList unfinished;
  DictBuilder builder;
  for (const Issue &issue : instance->preview(instance->interpret(probe), builder)) {
    if (issue.message.startsWith(QLatin1String("not implemented yet: ")))
      unfinished << issue.message.mid(21);
  }
  unfinished.removeDuplicates();

  return {{QStringLiteral("id"), definition->id},
          {QStringLiteral("displayName"), definition->displayName},
          {QStringLiteral("family"), definition->family},
          {QStringLiteral("algorithm"), definition->algorithm},
          {QStringLiteral("tags"), tagMap(definition->tags)},
          // "adjustable" or "fixed" for a transient solver, empty for a steady one
          {QStringLiteral("timeStep"), timeStepKind(*definition)},
          {QStringLiteral("modules"), definition->modules()},
          {QStringLiteral("fields"), fields},
          {QStringLiteral("runSteps"), steps},
          {QStringLiteral("turbulenceModels"), allowedModels(*definition, QStringLiteral("turbulence"))},
          {QStringLiteral("rheologyModels"), allowedModels(*definition, QStringLiteral("rheology"))},
          {QStringLiteral("unfinished"), unfinished}};
}

QVariantMap PhysicsSetup::regionValues() const {
  const CaseSetup &setup = m_project->caseModel().setup;
  QVariantMap values;
  if (setup.tree.regions.isEmpty())
    return values;
  const QString name = regionOrCurrent({});
  const EffectiveCase found = effective();
  const EffectiveRegion *region = found.region(name);
  if (!region) {
    // No solver: what is stored
    const QString prefix = ScopePath::region(name) + QStringLiteral("/modules");
    for (const QString &path : setup.values.paths(prefix)) {
      const QStringList segments = ScopePath::split(path.mid(prefix.size()));
      if (segments.size() == 2)
        values.insert(segments.join(QLatin1Char('.')), setup.values.value(path).toVariant());
    }
    return values;
  }
  for (auto it = region->options.cbegin(); it != region->options.cend(); ++it)
    values.insert(QString(it.key()).replace(QLatin1Char('/'), QLatin1Char('.')), it.value().toVariant());
  if (region->materialKind == QLatin1String("incompressibleFluid") && region->material.contains(QStringLiteral("nu")))
    values.insert(QStringLiteral("incompressibleFlow.nu"), region->material.value(QStringLiteral("nu")).toDouble());
  return values;
}

QStringList PhysicsSetup::availableTagValues(const QString &facet, const QVariantMap &selectedTags) const {
  return m_registry.availableTagValues(facet, selectedTags);
}

QVariantMap PhysicsSetup::resolveSolver(const QVariantMap &selectedTags) const {
  return m_registry.resolveSolver(selectedTags);
}

QStringList PhysicsSetup::matchingSolvers(const QVariantMap &selectedTags) const {
  return m_registry.matchingSolvers(selectedTags);
}

void PhysicsSetup::store(const CaseSetup &given, bool solverInfoChanged) {
  // Settings given by an expression follow their parameters
  CaseSetup setup = given;
  Parameters::resolve(setup);
  m_project->setSetup(setup);
  forgetExpressions();
  if (m_project->hasProject())
    m_project->saveProject();
  emit regionChanged();
  // What the solver needs follows the settings: its fields, for one
  if (solverInfoChanged)
    emit solverChanged();
}

bool PhysicsSetup::setSolver(const QString &id) {
  const SolverDefinition *definition = m_registry.definition(id);
  if (!id.isEmpty() && (!definition || definition->role != QLatin1String("main")))
    return false;
  if (definition) {
    CaseSetup setup = m_project->caseModel().setup;
    const Blueprint &blueprint = definition->blueprint;
    // A single region of a type the solver has none of becomes its type: laplacianFoam's
    // region is solid. Every other value stays, dormant where the solver has no place.
    if (setup.tree.regions.size() == 1 && !blueprint.region(setup.tree.regions.first().type))
      setup.tree.regions.first().type = blueprint.regions.first().type;
    for (const RegionScope &region : setup.tree.regions) {
      const Blueprint::RegionSpec *spec = blueprint.region(region.type);
      const QString path = ScopePath::region(region.name) + QStringLiteral("/material");
      if (spec && !spec->materialKind.isEmpty() && setup.values.value(path).toString().isEmpty())
        setup.values.set(path, starterMaterial(m_registry.catalog(), spec->materialKind));
    }
    m_project->setSetup(setup);
  }
  m_project->setSolver(id);
  if (m_project->hasProject())
    m_project->saveProject();
  emit regionChanged();
  return true;
}

void PhysicsSetup::setRegionValue(const QString &key, const QVariant &value) {
  CaseSetup setup = m_project->caseModel().setup;
  if (setup.tree.regions.isEmpty())
    return;
  const QString region = regionOrCurrent({});
  if (key == QLatin1String("incompressibleFlow.nu")) {
    // ν is a property of the region's material: a starter material is copied into one
    // of the user's, which then takes the value
    const QString materialPath = ScopePath::region(region) + QStringLiteral("/material");
    const QString current = setup.values.value(materialPath).toString();
    Material *own = nullptr;
    for (Material &material : setup.materials) {
      if (material.name == current && material.kind == QLatin1String("incompressibleFluid"))
        own = &material;
    }
    if (!own) {
      QJsonObject properties = m_registry.catalog()
                                   .material(current, QStringLiteral("incompressibleFluid"))
                                   .value(QStringLiteral("properties"))
                                   .toObject();
      if (properties.isEmpty())
        properties = {{QStringLiteral("nu"), 1e-05}, {QStringLiteral("rho"), 1}};
      QString name = QStringLiteral("Fluid");
      for (int i = 2; setup.material(name); ++i)
        name = QStringLiteral("Fluid%1").arg(i);
      setup.materials.append({name, QStringLiteral("incompressibleFluid"), properties});
      own = &setup.materials.last();
      setup.values.set(materialPath, name);
    }
    own->properties.insert(QStringLiteral("nu"), value.toDouble());
  } else {
    const QString module = key.section(QLatin1Char('.'), 0, 0);
    const QString setting = key.section(QLatin1Char('.'), 1);
    if (module.isEmpty() || setting.isEmpty())
      return;
    const QString path = ScopePath::moduleOption(region, module, setting);
    if (setup.values.value(path).toVariant() == value)
      return;
    setup.values.set(path, QJsonValue::fromVariant(value));
  }
  store(setup, true);
}

QStringList PhysicsSetup::bcTypes(const QString &field) const {
  const CaseSetup &setup = m_project->caseModel().setup;
  const EffectiveCase found = effective();
  const EffectiveRegion *region = setup.tree.regions.isEmpty() ? nullptr : found.region(regionOrCurrent({}));
  const EffectiveField *spec = region ? region->field(field) : nullptr;
  if (!spec)
    return {};
  QStringList types;
  const QJsonObject byRole = spec->spec.value(QStringLiteral("bcByRole")).toObject();
  for (auto it = byRole.begin(); it != byRole.end(); ++it) {
    for (const QJsonValue &type : it.value().toObject().value(QStringLiteral("allowed")).toArray()) {
      if (!types.contains(type.toString()))
        types << type.toString();
    }
  }
  return types + BlueprintInterpreter::constraintRoles();
}

QVariantList PhysicsSetup::scopes() const {
  const EffectiveCase found = effective();
  QVariantList list;
  for (const EffectiveRegion &region : found.regions) {
    list.append(QVariantMap{{QStringLiteral("path"), ScopePath::region(region.name)},
                            {QStringLiteral("kind"), QStringLiteral("region")},
                            {QStringLiteral("name"), region.name},
                            {QStringLiteral("type"), region.type}});
    for (const EffectivePatch &patch : region.patches)
      list.append(QVariantMap{{QStringLiteral("path"), ScopePath::patch(region.name, patch.name)},
                              {QStringLiteral("kind"), QStringLiteral("patch")},
                              {QStringLiteral("name"), patch.name},
                              {QStringLiteral("type"), patch.role}});
    for (const EffectiveCollection &collection : region.collections) {
      for (const EffectiveItem &item : collection.items)
        list.append(QVariantMap{{QStringLiteral("path"), ScopePath::item(region.name, collection.name, item.name)},
                                {QStringLiteral("kind"), QStringLiteral("item")},
                                {QStringLiteral("name"), item.name},
                                {QStringLiteral("type"), collection.name}});
    }
  }
  for (const EffectiveInterface &interface : found.interfaces)
    list.append(QVariantMap{{QStringLiteral("path"), QStringLiteral("interfaces/") + interface.name},
                            {QStringLiteral("kind"), QStringLiteral("interface")},
                            {QStringLiteral("name"), interface.name},
                            {QStringLiteral("type"), QStringLiteral("%1 %2").arg(interface.first, interface.second)}});
  return list;
}

QStringList PhysicsSetup::fields(const QString &regionPath) const {
  const EffectiveCase found = effective();
  const EffectiveRegion *region = found.region(ScopePath::split(regionPath).value(1));
  return region ? region->fieldNames() : QStringList();
}

QStringList PhysicsSetup::allowedBcs(const QString &patchPath, const QString &field) const {
  const QStringList segments = ScopePath::split(patchPath);
  const EffectiveCase found = effective();
  const EffectiveRegion *region = found.region(segments.value(1));
  if (!region)
    return {};
  for (const EffectivePatch &patch : region->patches) {
    if (patch.name == segments.value(3))
      return patch.bcs.value(field).allowed;
  }
  return {};
}

QVariant PhysicsSetup::value(const QString &path) const {
  const CaseSetup &setup = m_project->caseModel().setup;
  const EffectiveCase found = effective();
  const QJsonValue stored = setup.values.value(path);
  if (!stored.isUndefined() && (!hasSolver() || found.applies(path)))
    return stored.toVariant();
  // As the solver uses it, by default
  const QStringList segments = ScopePath::split(path);
  const EffectiveRegion *region = segments.value(0) == QLatin1String("regions") ? found.region(segments.value(1)) : nullptr;
  if (!region || !found.applies(path))
    return {};
  const QString kind = segments.value(2);
  if (kind == QLatin1String("modules") && segments.size() == 5)
    return region->options.value(segments[3] + QLatin1Char('/') + segments[4]).toVariant();
  if (kind == QLatin1String("material"))
    return region->materialName;
  if (kind == QLatin1String("initialFields") && segments.size() == 4) {
    const EffectiveField *field = region->field(segments[3]);
    return field ? field->internal.toVariant() : QVariant();
  }
  if (kind == QLatin1String("patches") && segments.size() >= 5) {
    for (const EffectivePatch &patch : region->patches) {
      if (patch.name != segments[3])
        continue;
      if (segments[4] == QLatin1String("role"))
        return patch.role;
      const EffectiveBc bc = patch.bcs.value(segments[4]);
      if (segments.value(5) == QLatin1String("type"))
        return bc.type;
      return bc.params.value(segments.value(5)).toVariant();
    }
  }
  if (const EffectiveCollection *collection = region->collection(kind); collection && segments.size() == 5) {
    for (const EffectiveItem &item : collection->items) {
      if (item.name == segments[3])
        return segments[4] == QLatin1String("material") ? QVariant(item.materialName) : item.values.value(segments[4]).toVariant();
    }
  }
  return {};
}

bool PhysicsSetup::setValue(const QString &path, const QVariant &value) {
  const QStringList segments = ScopePath::split(path);
  if (segments.size() < 2 || (segments.first() != QLatin1String("case") && segments.first() != QLatin1String("regions") &&
                              segments.first() != QLatin1String("interfaces")))
    return false;
  CaseSetup setup = m_project->caseModel().setup;
  setup.values.set(path, value.isValid() ? QJsonValue::fromVariant(value) : QJsonValue(QJsonValue::Undefined));
  store(setup, true);
  return true;
}

bool PhysicsSetup::setValueJson(const QString &path, const QString &json) {
  if (json.trimmed().isEmpty())
    return setValue(path, QVariant());
  // Wrapped, so a bare number or string parses too
  const QJsonDocument document = QJsonDocument::fromJson(QByteArray("[") + json.toUtf8() + QByteArray("]"));
  if (!document.isArray() || document.array().size() != 1)
    return false;
  const QJsonValue value = document.array().first();
  const QStringList segments = ScopePath::split(path);
  if (segments.size() < 2 || (segments.first() != QLatin1String("case") && segments.first() != QLatin1String("regions") &&
                              segments.first() != QLatin1String("interfaces")))
    return false;
  CaseSetup setup = m_project->caseModel().setup;
  if (setup.values.value(path) == value)
    return true;
  setup.values.set(path, value);
  store(setup, true);
  return true;
}

bool PhysicsSetup::applyPresetJson(const QString &patchPath, const QString &preset, const QString &inputs,
                                   const QString &expressions) {
  const QJsonObject numbers = QJsonDocument::fromJson(inputs.toUtf8()).object();
  if (!applyPreset(patchPath, preset, numbers.toVariantMap()))
    return false;
  const QJsonObject given = QJsonDocument::fromJson(expressions.toUtf8()).object();
  if (given.isEmpty())
    return true;
  // Where each input went: the preset again on a copy, with numbers no setting has
  QMap<QString, QString> byKey;
  for (auto it = given.begin(); it != given.end(); ++it)
    byKey.insert(it.key(), it.value().toString());
  const QHash<qint64, QString> marks = ParameterReferences::sentinels(byKey.keys());
  QJsonValue marked = numbers;
  for (auto it = marks.cbegin(); it != marks.cend(); ++it)
    marked = ValueStore::withNumberAt(marked, it.value(), double(it.key()));
  CaseSetup setup = m_project->caseModel().setup;
  CaseSetup copy = setup;
  const QStringList segments = ScopePath::split(patchPath);
  if (hasErrors(BlueprintInterpreter(m_registry.catalog(), m_adapter.get())
                    .applyPreset(*m_registry.definition(solver()), copy, segments[1], segments[3], preset, marked.toObject())))
    return true;
  const std::function<void(const QString &, const QJsonValue &, const QString &)> find =
      [&](const QString &path, const QJsonValue &value, const QString &pointer) {
        const QString prefix = pointer.isEmpty() ? QString() : pointer + QLatin1Char('/');
        if (value.isArray()) {
          for (int i = 0; i < value.toArray().size(); ++i)
            find(path, value.toArray().at(i), prefix + QString::number(i));
        } else if (value.isObject()) {
          const QJsonObject object = value.toObject();
          for (auto it = object.begin(); it != object.end(); ++it)
            find(path, it.value(), prefix + it.key());
        } else if (value.isDouble()) {
          const QString input = marks.value(qint64(std::llround(std::abs(value.toDouble()))));
          if (!input.isEmpty())
            setup.values.setExpression(ValueStore::expressionKey(path, pointer),
                                       value.toDouble() < 0 ? QStringLiteral("-(%1)").arg(byKey.value(input)) : byKey.value(input));
        }
      };
  for (const QString &path : copy.values.paths()) {
    // The preset's own inputs are a record of it, not settings
    if (path.startsWith(patchPath + QLatin1Char('/')) && !path.startsWith(patchPath + QStringLiteral("/preset/")))
      find(path, copy.values.value(path), {});
  }
  store(setup, true);
  return true;
}

bool PhysicsSetup::isDormant(const QString &path) const {
  if (!m_project->caseModel().setup.values.contains(path) || !hasSolver())
    return false;
  return !effective().applies(path);
}

QStringList PhysicsSetup::dormantPaths() const {
  if (!hasSolver())
    return {};
  const EffectiveCase found = effective();
  QStringList paths;
  for (const QString &path : m_project->caseModel().setup.values.paths()) {
    if (!found.applies(path))
      paths << path;
  }
  return paths;
}

bool PhysicsSetup::applyPreset(const QString &patchPath, const QString &preset, const QVariantMap &inputs) {
  const SolverDefinition *definition = m_registry.definition(solver());
  const QStringList segments = ScopePath::split(patchPath);
  if (!definition || segments.size() != 4)
    return false;
  CaseSetup setup = m_project->caseModel().setup;
  const QList<Issue> issues = BlueprintInterpreter(m_registry.catalog(), m_adapter.get())
                                  .applyPreset(*definition, setup, segments[1], segments[3], preset, QJsonObject::fromVariantMap(inputs));
  if (hasErrors(issues))
    return false;
  store(setup, true);
  return true;
}

bool PhysicsSetup::addItem(const QString &collectionPath, const QString &name) {
  const QStringList segments = ScopePath::split(collectionPath);
  CaseSetup setup = m_project->caseModel().setup;
  RegionScope *region = segments.size() == 3 ? setup.tree.region(segments[1]) : nullptr;
  if (!region || !isWord(name) || region->collections.value(segments[2]).contains(name))
    return false;
  region->collections[segments[2]].append(name);
  store(setup, true);
  return true;
}

bool PhysicsSetup::removeItem(const QString &collectionPath, const QString &name) {
  const QStringList segments = ScopePath::split(collectionPath);
  CaseSetup setup = m_project->caseModel().setup;
  RegionScope *region = segments.size() == 3 ? setup.tree.region(segments[1]) : nullptr;
  if (!region || !region->collections.value(segments[2]).contains(name))
    return false;
  region->collections[segments[2]].removeAll(name);
  if (region->collections[segments[2]].isEmpty())
    region->collections.remove(segments[2]);
  // Deleting an item deletes its settings, and its pairs'; only a solver change keeps
  // values dormant
  setup.values.removeWithin(ScopePath::item(segments[1], segments[2], name));
  const QString pairs = ScopePath::region(segments[1]) + QStringLiteral("/pairs/") + segments[2] + QLatin1Char('/');
  for (const QString &path : setup.values.paths(ScopePath::region(segments[1]) + QStringLiteral("/pairs/") + segments[2])) {
    const QStringList members = path.mid(pairs.size()).section(QLatin1Char('/'), 0, 0).split(QLatin1Char('+'));
    if (members.contains(name))
      setup.values.remove(path);
  }
  store(setup, true);
  return true;
}

bool PhysicsSetup::moveItem(const QString &collectionPath, const QString &name, int index) {
  const QStringList segments = ScopePath::split(collectionPath);
  CaseSetup setup = m_project->caseModel().setup;
  RegionScope *region = segments.size() == 3 ? setup.tree.region(segments[1]) : nullptr;
  if (!region)
    return false;
  QStringList &items = region->collections[segments[2]];
  const int from = items.indexOf(name);
  if (from < 0 || index < 0 || index >= items.size())
    return false;
  if (from == index)
    return true;
  // Settings are by name, so they follow the item
  items.move(from, index);
  store(setup, true);
  return true;
}

QStringList PhysicsSetup::selectorSurfaces() const {
  return m_project->hasProject() ? InitializationSurfaces::available(m_project->projectDirectory()) : QStringList();
}

QString PhysicsSetup::importSelectorSurface(const QString &path) {
  if (!m_project->hasProject() || !QFileInfo(path).isFile())
    return {};
  // A name OpenFOAM reads, which no other file of geometry/ has unless it is this one
  QString name = QFileInfo(path).completeBaseName();
  name.replace(QRegularExpression(QStringLiteral(R"([^A-Za-z0-9_.\-])")), QStringLiteral("_"));
  if (name.isEmpty() || name.front() == QLatin1Char('.') || name.front() == QLatin1Char('-'))
    name.prepend(QLatin1Char('_'));
  const QString base = name;
  const QDir geometry(QDir(m_project->projectDirectory()).filePath(QStringLiteral("geometry")));
  QDir().mkpath(geometry.path());
  for (int i = 2; QFile::exists(geometry.filePath(name + QStringLiteral(".stl"))) &&
                  QFileInfo(geometry.filePath(name + QStringLiteral(".stl"))).canonicalFilePath() != QFileInfo(path).canonicalFilePath();
       ++i)
    name = base + QString::number(i);
  const QString target = geometry.filePath(name + QStringLiteral(".stl"));
  if (QFileInfo(target).canonicalFilePath() != QFileInfo(path).canonicalFilePath() && !QFile::copy(path, target))
    return {};
  emit regionChanged();
  return name;
}

namespace {

QVariantList pointList(const Selector::Point &p) { return {p[0], p[1], p[2]}; }

QJsonObject parseSelector(const QString &json) { return QJsonDocument::fromJson(json.toUtf8()).object(); }

} // namespace

// The STL frame of a surface selector, from the project's geometry/
static bool surfaceFrame(const ProjectManager *project, const QJsonObject &selector, Selector::Point &centre, double &half,
                         QString *file = nullptr) {
  const QString name = Selector::surfaceName(selector);
  if (name.isEmpty() || !project->hasProject())
    return false;
  const QString path = InitializationSurfaces::projectFile(project->projectDirectory(), name);
  if (file)
    *file = path;
  return InitializationSurfaces::frame(path, centre, half);
}

QVariantMap PhysicsSetup::selectorScene(const QString &selectorJson) const {
  const QJsonObject selector = parseSelector(selectorJson);
  const QString type = selector.value(QStringLiteral("type")).toString();
  static const QStringList kDrawn = {QStringLiteral("box"), QStringLiteral("sphere"), QStringLiteral("cylinder"), QStringLiteral("surface"),
                                     QStringLiteral("level")};
  if (!kDrawn.contains(type) || !Selector::problems(selector).isEmpty())
    return {};
  QVariantMap scene = selector.toVariantMap();
  Selector::Point centre{};
  double half = 0;
  if (type == QLatin1String("surface")) {
    QString file;
    if (!surfaceFrame(m_project, selector, centre, half, &file))
      return {};
    scene.insert(QStringLiteral("stl"), file);
    scene.insert(QStringLiteral("stlCentre"), pointList(centre));
    scene.insert(QStringLiteral("scale"), Selector::surfaceScale(selector));
    scene.insert(QStringLiteral("translate"), pointList(Selector::surfaceTranslate(selector)));
  }
  QVariantList handles;
  for (const Selector::Handle &handle : Selector::handles(selector, centre, half))
    handles.append(QVariantMap{{QStringLiteral("origin"), pointList(handle.origin)},
                               {QStringLiteral("direction"), pointList(handle.direction)},
                               {QStringLiteral("role"), handle.role}});
  scene.insert(QStringLiteral("handles"), handles);
  return scene;
}

QString PhysicsSetup::dragSelector(const QString &selectorJson, int handle, double distance, double step) const {
  const QJsonObject selector = parseSelector(selectorJson);
  Selector::Point centre{};
  double half = 0;
  surfaceFrame(m_project, selector, centre, half);
  return QString::fromUtf8(QJsonDocument(Selector::dragged(selector, handle, distance, centre, half, step)).toJson(QJsonDocument::Compact));
}

QVariantList PhysicsSetup::issuesUnder(const QString &prefix) const {
  QVariantList list;
  for (const QVariant &issue : issues()) {
    if (issue.toMap().value(QStringLiteral("target")).toString().startsWith(prefix))
      list.append(issue);
  }
  return list;
}

QVariantList PhysicsSetup::issues() const {
  const auto instance = createSolver();
  if (!instance || m_collectingUnits)
    return {};
  QVariantList list;
  const EffectiveCase effective = instance->interpret(m_project->caseModel().setup);
  const QList<Issue> meshChecks = m_project->hasCase() ? VoFChecks::check(effective, VoFChecks::latestMeshReport(m_project->caseDirectory()))
                                                     : QList<Issue>{};
  // A value given by an expression in units other than the setting's: a warning, as the
  // number is used as it is
  const QList<Issue> unitWarnings = Parameters::unitWarnings(m_project->caseModel().setup, expectedUnits());
  for (const Issue &issue : instance->validate(effective) + InitializationSurfaces::check(effective, m_project->projectDirectory()) +
                                meshChecks + unitWarnings)
    list.append(QVariantMap{{QStringLiteral("severity"), severityName(issue.severity)},
                            {QStringLiteral("message"), issue.message},
                            {QStringLiteral("target"), issue.target}});
  return list;
}

QVariantList PhysicsSetup::regions() const {
  QVariantList list;
  for (const RegionScope &region : m_project->caseModel().setup.tree.regions)
    list.append(QVariantMap{{QStringLiteral("name"), region.name}, {QStringLiteral("type"), region.type}});
  return list;
}

QString PhysicsSetup::regionOrCurrent(const QString &name) const {
  const QVector<RegionScope> &regions = m_project->caseModel().setup.tree.regions;
  for (const QString &wanted : {name, m_currentRegion}) {
    for (const RegionScope &region : regions) {
      if (!wanted.isEmpty() && region.name == wanted)
        return wanted;
    }
  }
  return regions.isEmpty() ? QString() : regions.first().name;
}

QString PhysicsSetup::currentRegion() const { return regionOrCurrent({}); }

void PhysicsSetup::setCurrentRegion(const QString &region) {
  if (region == m_currentRegion)
    return;
  m_currentRegion = region;
  emit regionChanged();
}

void PhysicsSetup::syncRegions(const QVariantList &regions, const QVariantMap &stlTypes) {
  CaseSetup setup = m_project->caseModel().setup;
  QStringList names;
  for (const QVariant &entry : regions)
    names << entry.toMap().value(QStringLiteral("name")).toString();
  static const QStringList kRoles = {QStringLiteral("inlet"), QStringLiteral("outlet"), QStringLiteral("wall"),
                                     QStringLiteral("symmetry"), QStringLiteral("empty")};
  const SolverDefinition *definition = m_registry.definition(m_project->caseModel().solver);
  QVector<RegionScope> next;
  for (const QVariant &entry : regions) {
    const QVariantMap map = entry.toMap();
    const QString name = map.value(QStringLiteral("name")).toString();
    const QString type = map.value(QStringLiteral("type")).toString();
    // What it had before (its collections: monitors, phases) stays
    RegionScope region{name, type, {}, {}};
    for (const RegionScope &old : setup.tree.regions) {
      if (old.name == name)
        region.collections = old.collections;
    }
    region.patches = map.value(QStringLiteral("patches")).toStringList();
    const QVariantMap meshTypes = map.value(QStringLiteral("patchTypes")).toMap();
    for (const QString &patch : std::as_const(region.patches)) {
      // An interface's role is the interpreter's: it couples the two regions
      if (patch.startsWith(name + QStringLiteral("_to_")) && names.contains(patch.mid(name.size() + 4)))
        continue;
      const QString rolePath = ScopePath::patch(name, patch) + QStringLiteral("/role");
      if (setup.values.contains(rolePath))
        continue;
      // A patch made from an STL's patch keeps that one's type (a fluid's port as its inlet)
      QString role = stlTypes.value(patch).toString();
      if (!kRoles.contains(role))
        role = meshTypes.value(patch).toString();
      if (type == QLatin1String("solid") && !QStringList{QStringLiteral("empty"), QStringLiteral("symmetry")}.contains(role))
        role = QStringLiteral("wall");
      if (kRoles.contains(role))
        setup.values.set(rolePath, role);
    }
    // A starter material of its kind, where the solver says which
    const QString materialPath = ScopePath::region(name) + QStringLiteral("/material");
    if (definition && setup.values.value(materialPath).toString().isEmpty()) {
      if (const Blueprint::RegionSpec *spec = definition->blueprint.region(type); spec && !spec->materialKind.isEmpty())
        setup.values.set(materialPath, starterMaterial(m_registry.catalog(), spec->materialKind));
    }
    next << region;
  }
  if (next.isEmpty())
    return;
  setup.tree.regions = next;
  if (setup == m_project->caseModel().setup)
    return;
  store(setup, true);
}

void PhysicsSetup::followPatchRename(const QString &regionName, const QString &from, const QString &to) {
  CaseSetup setup = m_project->caseModel().setup;
  if (setup.tree.regions.isEmpty() || from == to)
    return;
  const QString region = regionName.isEmpty() ? setup.tree.regions.first().name : regionName;
  const QString source = ScopePath::patch(region, from);
  const QString target = ScopePath::patch(region, to);
  setup.values.removeWithin(target);
  for (const QString &path : setup.values.paths(source))
    setup.values.set(target + path.mid(source.size()), setup.values.value(path));
  // Monitors (addons) on the patch: a patch parameter naming it, or a list holding it
  const QString addons = ScopePath::region(region) + QStringLiteral("/addons.");
  for (const QString &path : setup.values.paths(ScopePath::region(region))) {
    if (!path.startsWith(addons))
      continue;
    const QJsonValue value = setup.values.value(path);
    if (value.isString() && value.toString() == from) {
      setup.values.set(path, to);
    } else if (value.isArray()) {
      QJsonArray list = value.toArray();
      bool changed = false;
      for (qsizetype i = 0; i < list.size(); ++i) {
        if (list[i].toString() == from)
          list[i] = to, changed = true;
      }
      if (changed)
        setup.values.set(path, list);
    }
  }
  for (RegionScope &scope : setup.tree.regions) {
    if (scope.name == region) {
      const qsizetype index = scope.patches.indexOf(from);
      if (index >= 0)
        scope.patches[index] = to;
    }
  }
  if (setup == m_project->caseModel().setup)
    return;
  store(setup, true);
}

void PhysicsSetup::syncPatches(const QStringList &names, const QVariantMap &types) {
  CaseSetup setup = m_project->caseModel().setup;
  // Regions of a multi-region case come from the split mesh, not from this
  if (setup.tree.regions.size() != 1)
    return;
  RegionScope &region = setup.tree.regions.first();
  static const QStringList kRoles = {QStringLiteral("inlet"), QStringLiteral("outlet"), QStringLiteral("wall"),
                                     QStringLiteral("symmetry"), QStringLiteral("empty")};
  // A solid has no inlets or outlets: each patch is a wall, but for a constraint (a 2D
  // case's empty sides)
  const bool solid = region.type == QLatin1String("solid");
  for (const QString &name : names) {
    const QString rolePath = ScopePath::patch(region.name, name) + QStringLiteral("/role");
    QString type = types.value(name).toString();
    if (solid && (type.isEmpty() || type == QLatin1String("patch") || type == QLatin1String("inlet") || type == QLatin1String("outlet")))
      type = QStringLiteral("wall");
    if (!setup.values.contains(rolePath) && kRoles.contains(type))
      setup.values.set(rolePath, type);
  }
  region.patches = names;
  if (setup == m_project->caseModel().setup)
    return;
  store(setup, true);
}
