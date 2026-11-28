#include "SolverRegistry.h"

#include "ForkAdapter.h"
#include "JsonSchema.h"
#include "ModuleFactory.h"
#include "SolverFamilies.h"
#include "StepPipeline.h"
#include "catalog/Catalog.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace {

const QStringList kFamilies = {QStringLiteral("segregated"), QStringLiteral("densityBased"), QStringLiteral("multiRegion"),
                               QStringLiteral("solid"), QStringLiteral("init")};
const QStringList kForks = {QStringLiteral("esi"), QStringLiteral("foundation")};
const QStringList kRegionTypes = {QStringLiteral("fluid"), QStringLiteral("solid")};

QStringList selection(const QVariant &value) {
  if (value.typeId() == QMetaType::QString)
    return {value.toString()};
  return value.toStringList();
}

std::map<QString, std::unique_ptr<IPhysicsModule>> createModules(const QStringList &ids) {
  std::map<QString, std::unique_ptr<IPhysicsModule>> modules;
  for (const QString &id : ids) {
    if (auto module = createPhysicsModule(id))
      modules.emplace(id, std::move(module));
  }
  return modules;
}

void collectTodos(const QJsonValue &value, const QString &path, QStringList &todos) {
  if (value.isObject()) {
    const QJsonObject obj = value.toObject();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
      if (it.key() == QLatin1String("_todo"))
        todos << QStringLiteral("solvers.json: %1: %2").arg(path, it.value().toString());
      else
        collectTodos(it.value(), path + QLatin1Char('.') + it.key(), todos);
    }
  } else if (value.isArray()) {
    const QJsonArray array = value.toArray();
    for (int i = 0; i < array.size(); ++i) {
      const QString id = array[i].toObject().value(QStringLiteral("id")).toString();
      collectTodos(array[i], path + (id.isEmpty() ? QStringLiteral("[%1]").arg(i) : QLatin1Char('.') + id), todos);
    }
  }
}

QByteArray readResource(const QString &path, QStringList &errors) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    errors << QStringLiteral("Cannot read %1").arg(path);
    return {};
  }
  return file.readAll();
}

} // namespace

SolverRegistry::SolverRegistry(QObject *parent) : SolverRegistry(Catalog::bundled(), parent) {
  // The bundled file is held to its schema as well
  QStringList problems;
  const QByteArray json = readResource(QStringLiteral(":/storm/solvers/solvers.json"), problems);
  const QByteArray schema = readResource(QStringLiteral(":/storm/solvers/solvers.schema.json"), problems);
  for (const QString &error : JsonSchema(QJsonDocument::fromJson(schema).object()).errors(QJsonDocument::fromJson(json).object()))
    problems << QStringLiteral("solvers.json: ") + error;
  m_errors = problems + m_errors;
}

SolverRegistry::SolverRegistry(const Catalog &catalog, QObject *parent) : QObject(parent), m_catalog(catalog) {
  QStringList problems;
  const QByteArray json = readResource(QStringLiteral(":/storm/solvers/solvers.json"), problems);
  if (problems.isEmpty())
    load(json);
  m_errors = problems + m_errors;
}

bool SolverRegistry::load(const QByteArray &json) {
  m_facets.clear();
  m_definitions.clear();
  m_errors.clear();
  m_todos.clear();
  QJsonParseError parseError;
  const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
    m_errors << QStringLiteral("solvers.json is not a JSON object: %1").arg(parseError.errorString());
    return false;
  }
  check(document.object());
  return m_errors.isEmpty();
}

void SolverRegistry::check(const QJsonObject &root) {
  if (!root.value(QStringLiteral("version")).isString())
    m_errors << QStringLiteral("version: missing");

  QMap<QString, QSet<QString>> allowed;
  const QJsonArray facets = root.value(QStringLiteral("facets")).toArray();
  if (facets.isEmpty())
    m_errors << QStringLiteral("facets: missing or empty");
  for (int i = 0; i < facets.size(); ++i) {
    const QJsonObject obj = facets[i].toObject();
    Facet facet;
    facet.id = obj.value(QStringLiteral("id")).toString();
    facet.label = obj.value(QStringLiteral("label")).toString(facet.id);
    facet.multi = obj.value(QStringLiteral("type")).toString() == QLatin1String("multi");
    facet.narrows = obj.value(QStringLiteral("narrows")).toBool(true);
    for (const QJsonValue &value : obj.value(QStringLiteral("values")).toArray())
      facet.values << value.toString();
    const QString where = QStringLiteral("facets[%1]").arg(i);
    if (facet.id.isEmpty())
      m_errors << where + QStringLiteral(": no id");
    const QString type = obj.value(QStringLiteral("type")).toString();
    if (type != QLatin1String("single") && type != QLatin1String("multi"))
      m_errors << where + QStringLiteral(" (%1): type must be single or multi, not \"%2\"").arg(facet.id, type);
    if (facet.values.isEmpty())
      m_errors << where + QStringLiteral(" (%1): no values").arg(facet.id);
    allowed[facet.id] = QSet<QString>(facet.values.cbegin(), facet.values.cend());
    m_facets << facet;
  }

  const QJsonObject blueprints = root.value(QStringLiteral("blueprints")).toObject();
  collectTodos(blueprints, QStringLiteral("blueprints"), m_todos);
  QSet<QString> ids;
  const QJsonArray solvers = root.value(QStringLiteral("solvers")).toArray();
  collectTodos(solvers, QStringLiteral("solvers"), m_todos);
  if (solvers.isEmpty())
    m_errors << QStringLiteral("solvers: missing or empty");
  for (int i = 0; i < solvers.size(); ++i) {
    SolverDefinition definition = SolverDefinition::fromJson(solvers[i].toObject(), blueprints);
    const QString where = QStringLiteral("solvers[%1] (%2)").arg(i).arg(definition.id);
    QStringList problems;
    if (definition.id.isEmpty())
      problems << QStringLiteral("no id");
    else if (ids.contains(definition.id))
      problems << QStringLiteral("id used twice");
    ids.insert(definition.id);
    if (definition.displayName.isEmpty())
      problems << QStringLiteral("no displayName");
    if (!kFamilies.contains(definition.family))
      problems << QStringLiteral("unknown family \"%1\"").arg(definition.family);
    if (!definition.algorithm.isEmpty() && !allowed.value(QStringLiteral("algorithm")).contains(definition.algorithm))
      problems << QStringLiteral("unknown algorithm \"%1\"").arg(definition.algorithm);
    checkBlueprint(definition, problems);
    for (const auto *tags : {&definition.tags, &definition.limited}) {
      for (auto it = tags->cbegin(); it != tags->cend(); ++it) {
        if (!allowed.contains(it.key())) {
          problems << QStringLiteral("unknown facet \"%1\"").arg(it.key());
          continue;
        }
        for (const QString &tag : it.value()) {
          if (!allowed.value(it.key()).contains(tag))
            problems << QStringLiteral("unknown %1 tag \"%2\"").arg(it.key(), tag);
        }
      }
    }
    for (const QString &fork : kForks) {
      if (definition.executables.value(fork).command.isEmpty())
        problems << QStringLiteral("no %1 executable").arg(fork);
    }
    if (!definition.timeStep.isEmpty() && !definition.isTransient())
      problems << QStringLiteral("a time step (%1) for a solver that is not transient").arg(definition.timeStep);
    if (!allowed.value(QStringLiteral("role")).contains(definition.role))
      problems << QStringLiteral("unknown role \"%1\"").arg(definition.role);
    if (!allowed.value(QStringLiteral("tier")).contains(QStringLiteral("tier-%1").arg(definition.tier)))
      problems << QStringLiteral("unknown tier %1").arg(definition.tier);
    for (const QString &problem : problems)
      m_errors << where + QStringLiteral(": ") + problem;
    m_definitions << definition;
  }
}

void SolverRegistry::checkBlueprint(SolverDefinition &definition, QStringList &problems) const {
  const QStringList moduleIds = physicsModuleIds();
  Blueprint &blueprint = definition.blueprint;
  if (definition.blueprintJson.isEmpty()) {
    problems << (definition.blueprintRef.isEmpty() ? QStringLiteral("no blueprint")
                                                   : QStringLiteral("unknown blueprint \"%1\"").arg(definition.blueprintRef));
    return;
  }
  if (blueprint.regions.isEmpty())
    problems << QStringLiteral("no regions in its blueprint");
  const auto checkKind = [&](const QString &kind) {
    if (!kind.isEmpty() && m_catalog.materialKind(kind).isEmpty())
      problems << QStringLiteral("unknown material kind \"%1\"").arg(kind);
  };
  for (const Blueprint::RegionSpec &region : blueprint.regions) {
    if (!kRegionTypes.contains(region.type))
      problems << QStringLiteral("unknown region type \"%1\"").arg(region.type);
    if (region.modules.isEmpty())
      problems << QStringLiteral("no modules for %1 regions").arg(region.type);
    for (const QString &module : region.modules) {
      // A module is data in the catalog and a class that writes its entries
      if (m_catalog.module(module).isEmpty() || !moduleIds.contains(module))
        problems << QStringLiteral("unknown module \"%1\"").arg(module);
    }
    checkKind(region.materialKind);
  }
  for (const Blueprint::CollectionSpec &collection : blueprint.collections) {
    for (const QJsonValue &field : collection.fieldTemplates) {
      if (field.isString() && m_catalog.fieldIdByName(field.toString()).isEmpty())
        problems << QStringLiteral("%1: no field of the catalog is named %2").arg(collection.name, field.toString());
    }
    for (const QString &option : collection.pairOptions) {
      if (m_catalog.pairOption(option).isEmpty())
        problems << QStringLiteral("%1: unknown pair option \"%2\"").arg(collection.name, option);
    }
    if (!collection.itemSchemaRef.isEmpty() && m_catalog.itemSchema(collection.itemSchemaRef).isEmpty())
      problems << QStringLiteral("%1: unknown item schema \"%2\"").arg(collection.name, collection.itemSchemaRef);
    checkKind(collection.materialKind);
  }
  for (auto it = blueprint.interfaceBcs.cbegin(); it != blueprint.interfaceBcs.cend(); ++it) {
    if (m_catalog.bcType(it.value()).isEmpty())
      problems << QStringLiteral("unknown condition \"%1\" for %2 at interfaces").arg(it.value(), it.key());
  }
  for (Blueprint::StepSpec &step : blueprint.steps) {
    // A step named by id is the catalog's
    if (step.command.isEmpty()) {
      const QJsonObject declared = m_catalog.step(step.id);
      if (declared.isEmpty()) {
        problems << QStringLiteral("unknown step \"%1\"").arg(step.id);
        continue;
      }
      step.stage = declared.value(QStringLiteral("stage")).toString();
    }
    if (!StepPipeline::stages().contains(step.stage))
      problems << QStringLiteral("step %1 has an unknown stage \"%2\"").arg(step.id, step.stage);
  }
  if ((definition.family == QLatin1String("multiRegion")) != (blueprint.layout == QLatin1String("multiRegion")))
    problems << QStringLiteral("a multiRegion solver, and only one, has the multiRegion layout");
}

const SolverDefinition *SolverRegistry::definition(const QString &id) const {
  for (const SolverDefinition &definition : m_definitions) {
    if (definition.id == id)
      return &definition;
  }
  return nullptr;
}

std::unique_ptr<ISolver> SolverRegistry::createSolver(const QString &id, const IForkAdapter &adapter) const {
  const SolverDefinition *found = definition(id);
  if (!found)
    return nullptr;
  auto modules = createModules(found->modules());

  // A main solver can start from an init solver whose tags cover its own in each of the
  // init solver's facets: potentialFoam's incompressible, single-phase, isothermal flow
  // without gravity is simpleFoam's, icoFoam's, pisoFoam's, and pimpleFoam's, not interFoam's
  const SolverDefinition *init = nullptr;
  if (found->role == QLatin1String("main")) {
    for (const SolverDefinition &candidate : m_definitions) {
      if (candidate.role != QLatin1String("init") || candidate.tags.isEmpty())
        continue;
      bool covers = true;
      for (auto it = candidate.tags.cbegin(); it != candidate.tags.cend() && covers; ++it) {
        const QStringList own = found->tags.value(it.key());
        covers = !own.isEmpty();
        for (const QString &tag : own)
          covers = covers && it.value().contains(tag);
      }
      if (covers)
        init = &candidate;
    }
  }

  const QString &family = found->family;
  if (family == QLatin1String("segregated"))
    return std::make_unique<SegregatedSolver>(*found, std::move(modules), adapter, m_catalog, init);
  if (family == QLatin1String("densityBased"))
    return std::make_unique<DensityBasedSolver>(*found, std::move(modules), adapter, m_catalog, init);
  if (family == QLatin1String("multiRegion"))
    return std::make_unique<MultiRegionSolver>(*found, std::move(modules), adapter, m_catalog, nullptr);
  if (family == QLatin1String("solid"))
    return std::make_unique<SolidSolver>(*found, std::move(modules), adapter, m_catalog, nullptr);
  if (family == QLatin1String("init"))
    return std::make_unique<InitSolver>(*found, std::move(modules), adapter, m_catalog, nullptr);
  return nullptr;
}

QStringList SolverRegistry::supportedTags(const SolverDefinition &definition, const QString &facet) const {
  QStringList tags = definition.tags.value(facet);
  for (const QString &tag : definition.limited.value(facet)) {
    if (m_adapter && m_adapter->supports(definition.limitedFeature(facet, tag)))
      tags << tag;
  }
  return tags;
}

QVector<const SolverDefinition *> SolverRegistry::matching(const QVariantMap &selectedTags, bool includeHidden,
                                                           bool includeInit) const {
  QVector<const SolverDefinition *> found;
  for (const SolverDefinition &definition : m_definitions) {
    if ((definition.hidden && !includeHidden) || (definition.role == QLatin1String("init") && !includeInit))
      continue;
    bool matches = true;
    for (auto it = selectedTags.cbegin(); matches && it != selectedTags.cend(); ++it) {
      // A solver without the facet, where it does not apply, matches no choice in it
      const QStringList supported = supportedTags(definition, it.key());
      for (const QString &tag : selection(it.value()))
        matches = matches && supported.contains(tag);
    }
    if (matches)
      found << &definition;
  }
  return found;
}

QStringList SolverRegistry::matchingSolvers(const QVariantMap &selectedTags, bool includeHidden, bool includeInit) const {
  QStringList ids;
  for (const SolverDefinition *definition : matching(selectedTags, includeHidden, includeInit))
    ids << definition->id;
  return ids;
}

QStringList SolverRegistry::availableTagValues(const QString &facetId, const QVariantMap &selectedTags) const {
  QVariantMap others = selectedTags;
  others.remove(facetId);
  const QVector<const SolverDefinition *> remaining = matching(others);
  QStringList values;
  for (const Facet &facet : m_facets) {
    if (facet.id != facetId)
      continue;
    // In the facet's own order
    for (const QString &value : facet.values) {
      for (const SolverDefinition *definition : remaining) {
        if (supportedTags(*definition, facetId).contains(value)) {
          values << value;
          break;
        }
      }
    }
  }
  return values;
}

QVariantMap SolverRegistry::resolveSolver(const QVariantMap &selectedTags) const {
  // Turbulence and rheology are options checked against the solver, not a way to pick one
  QVariantMap narrowing;
  for (auto it = selectedTags.cbegin(); it != selectedTags.cend(); ++it) {
    for (const Facet &facet : m_facets) {
      if (facet.id == it.key() && facet.narrows)
        narrowing.insert(it.key(), it.value());
    }
  }
  const QStringList ids = matchingSolvers(narrowing);
  if (ids.size() == 1)
    return {{QStringLiteral("solver"), ids.first()}};
  return {{QStringLiteral("candidates"), ids}};
}
