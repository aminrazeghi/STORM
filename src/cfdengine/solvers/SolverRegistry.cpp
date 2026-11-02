#include "SolverRegistry.h"

#include "ForkAdapter.h"
#include "ModuleFactory.h"
#include "SolverFamilies.h"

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

SolverBase::Modules createModules(const QStringList &ids) {
  SolverBase::Modules modules;
  for (const QString &id : ids) {
    if (auto module = createPhysicsModule(id))
      modules.push_back(std::move(module));
  }
  return modules;
}

} // namespace

SolverRegistry::SolverRegistry(QObject *parent) : QObject(parent) {
  QFile file(QStringLiteral(":/ryujin/solvers/solvers.json"));
  if (file.open(QIODevice::ReadOnly))
    load(file.readAll());
  else
    m_errors << QStringLiteral("Cannot read %1").arg(file.fileName());
}

bool SolverRegistry::load(const QByteArray &json) {
  m_facets.clear();
  m_definitions.clear();
  m_errors.clear();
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

  const QStringList moduleIds = physicsModuleIds();
  QSet<QString> ids;
  const QJsonArray solvers = root.value(QStringLiteral("solvers")).toArray();
  if (solvers.isEmpty())
    m_errors << QStringLiteral("solvers: missing or empty");
  for (int i = 0; i < solvers.size(); ++i) {
    const SolverDefinition definition = SolverDefinition::fromJson(solvers[i].toObject());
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
    for (const QString &module : definition.modules) {
      if (!moduleIds.contains(module))
        problems << QStringLiteral("unknown module \"%1\"").arg(module);
    }
    for (auto it = definition.regionModules.cbegin(); it != definition.regionModules.cend(); ++it) {
      if (!kRegionTypes.contains(it.key()))
        problems << QStringLiteral("unknown region type \"%1\"").arg(it.key());
      for (const QString &module : it.value()) {
        if (!moduleIds.contains(module))
          problems << QStringLiteral("unknown module \"%1\" for %2 regions").arg(module, it.key());
      }
    }
    if (definition.modules.isEmpty() && definition.regionModules.isEmpty())
      problems << QStringLiteral("no modules");
    if (definition.family == QLatin1String("multiRegion") && definition.regionModules.isEmpty())
      problems << QStringLiteral("a multiRegion solver needs regionModules");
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
    if (!allowed.value(QStringLiteral("role")).contains(definition.role))
      problems << QStringLiteral("unknown role \"%1\"").arg(definition.role);
    if (!allowed.value(QStringLiteral("tier")).contains(QStringLiteral("tier-%1").arg(definition.tier)))
      problems << QStringLiteral("unknown tier %1").arg(definition.tier);
    for (const QString &problem : problems)
      m_errors << where + QStringLiteral(": ") + problem;
    m_definitions << definition;
  }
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
  std::map<QString, SolverBase::Modules> regionModules;
  for (auto it = found->regionModules.cbegin(); it != found->regionModules.cend(); ++it)
    regionModules[it.key()] = createModules(it.value());
  SolverBase::Modules modules = createModules(found->modules);

  // An incompressible main solver can start from potential flow
  const SolverDefinition *init = nullptr;
  if (found->role == QLatin1String("main")) {
    for (const SolverDefinition &candidate : m_definitions) {
      const QStringList compressibility = candidate.tags.value(QStringLiteral("compressibility"));
      if (candidate.role == QLatin1String("init") && !compressibility.isEmpty() &&
          found->tags.value(QStringLiteral("compressibility")) == compressibility)
        init = &candidate;
    }
  }

  const QString &family = found->family;
  if (family == QLatin1String("segregated"))
    return std::make_unique<SegregatedSolver>(*found, std::move(modules), std::move(regionModules), adapter, init);
  if (family == QLatin1String("densityBased"))
    return std::make_unique<DensityBasedSolver>(*found, std::move(modules), std::move(regionModules), adapter, init);
  if (family == QLatin1String("multiRegion"))
    return std::make_unique<MultiRegionSolver>(*found, std::move(modules), std::move(regionModules), adapter, nullptr);
  if (family == QLatin1String("solid"))
    return std::make_unique<SolidSolver>(*found, std::move(modules), std::move(regionModules), adapter, nullptr);
  if (family == QLatin1String("init"))
    return std::make_unique<InitSolver>(*found, std::move(modules), std::move(regionModules), adapter, nullptr);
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
