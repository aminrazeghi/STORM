#include "PhysicsSetup.h"

#include "../ProjectManager.h"
#include "solvers/IPhysicsModule.h"
#include "solvers/modules/RheologyModule.h"
#include "solvers/modules/TurbulenceModule.h"

#include <QSet>

namespace {

QVariantMap tagMap(const QMap<QString, QStringList> &tags) {
  QVariantMap map;
  for (auto it = tags.cbegin(); it != tags.cend(); ++it)
    map.insert(it.key(), it.value());
  return map;
}

QString commandLine(const Command &command) {
  return (QStringList{command.program} + command.arguments).join(QLatin1Char(' '));
}

} // namespace

PhysicsSetup::PhysicsSetup(ProjectManager *project, QObject *parent)
    : QObject(parent), m_project(project), m_adapter(IForkAdapter::create(FoamEnvironment::Variant::Esi)) {
  m_registry.setForkAdapter(m_adapter.get());
  connect(m_project, &ProjectManager::solverChanged, this, &PhysicsSetup::solverChanged);
  connect(m_project, &ProjectManager::projectOpened, this, &PhysicsSetup::regionChanged);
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
                            {QStringLiteral("role"), definition.role},
                            {QStringLiteral("tier"), definition.tier}});
  }
  return list;
}

QString PhysicsSetup::solver() const { return m_project->solver(); }

bool PhysicsSetup::hasSolver() const { return m_registry.definition(solver()) != nullptr; }

std::unique_ptr<ISolver> PhysicsSetup::createSolver() const { return m_registry.createSolver(solver(), *m_adapter); }

QStringList PhysicsSetup::allowedTurbulenceModels(const SolverDefinition &definition) const {
  const QStringList classes = definition.tags.value(QStringLiteral("turbulence"));
  QStringList models;
  for (const QString &model : TurbulenceModule::models()) {
    if (classes.contains(TurbulenceModule::modelClass(model)))
      models << model;
  }
  return models;
}

QStringList PhysicsSetup::allowedRheologyModels(const SolverDefinition &definition) const {
  QStringList tags = definition.tags.value(QStringLiteral("rheology"));
  for (const QString &tag : definition.limited.value(QStringLiteral("rheology"))) {
    if (m_adapter->supports(definition.limitedFeature(QStringLiteral("rheology"), tag)))
      tags << tag;
  }
  QStringList models;
  for (const QString &model : RheologyModule::models()) {
    const bool newtonian = model == QLatin1String("Newtonian");
    if (tags.contains(newtonian ? QStringLiteral("newtonian") : QStringLiteral("non-newtonian")))
      models << model;
  }
  return models;
}

QVariantMap PhysicsSetup::solverInfo() const {
  const SolverDefinition *definition = m_registry.definition(solver());
  if (!definition)
    return {};
  const auto instance = createSolver();
  const CaseModel &model = m_project->caseModel();

  QStringList modules = definition->modules;
  for (const QStringList &regionModules : definition->regionModules)
    modules += regionModules;
  modules.removeDuplicates();

  QVariantList fields;
  for (const Region &region : model.regions)
    fields.append(QVariantMap{{QStringLiteral("region"), region.name}, {QStringLiteral("fields"), instance->requiredFields(region)}});

  QStringList steps;
  for (const Command &command : instance->runSteps(model))
    steps << commandLine(command);

  // What generating its case would stop at, on a case shaped for the solver, so a
  // missing mesh or patch does not hide it
  CaseModel probe = model;
  Region &first = probe.regions.first();
  first.patches = {{QStringLiteral("inlet"), QStringLiteral("inlet")},
                   {QStringLiteral("outlet"), QStringLiteral("outlet")},
                   {QStringLiteral("wall"), QStringLiteral("wall")}};
  if (definition->family == QLatin1String("multiRegion") && probe.regions.size() < 2)
    probe.regions.append(Region{QStringLiteral("solid"), QStringLiteral("solid"), {}, {}});
  QStringList unfinished;
  DictBuilder builder;
  for (const Issue &issue : instance->generate(probe, builder)) {
    if (issue.message.startsWith(QLatin1String("not implemented yet: ")))
      unfinished << issue.message.mid(21);
  }
  unfinished.removeDuplicates();

  return {{QStringLiteral("id"), definition->id},
          {QStringLiteral("displayName"), definition->displayName},
          {QStringLiteral("family"), definition->family},
          {QStringLiteral("algorithm"), definition->algorithm},
          {QStringLiteral("tags"), tagMap(definition->tags)},
          {QStringLiteral("modules"), modules},
          {QStringLiteral("sections"), instance->uiSections()},
          {QStringLiteral("fields"), fields},
          {QStringLiteral("runSteps"), steps},
          {QStringLiteral("turbulenceModels"), allowedTurbulenceModels(*definition)},
          {QStringLiteral("rheologyModels"), allowedRheologyModels(*definition)},
          {QStringLiteral("unfinished"), unfinished}};
}

QVariantMap PhysicsSetup::regionValues() const { return m_project->caseModel().regions.first().values; }

QStringList PhysicsSetup::availableTagValues(const QString &facet, const QVariantMap &selectedTags) const {
  return m_registry.availableTagValues(facet, selectedTags);
}

QVariantMap PhysicsSetup::resolveSolver(const QVariantMap &selectedTags) const {
  return m_registry.resolveSolver(selectedTags);
}

QStringList PhysicsSetup::matchingSolvers(const QVariantMap &selectedTags) const {
  return m_registry.matchingSolvers(selectedTags);
}

bool PhysicsSetup::setSolver(const QString &id) {
  const SolverDefinition *definition = m_registry.definition(id);
  if (!id.isEmpty() && (!definition || definition->role != QLatin1String("main")))
    return false;
  if (definition) {
    QVector<Region> regions = m_project->caseModel().regions;
    Region &region = regions.first();
    region.type = definition->family == QLatin1String("solid") ? QStringLiteral("solid") : QStringLiteral("fluid");
    // A model the solver lacks becomes the most common one it has
    const QStringList turbulence = allowedTurbulenceModels(*definition);
    if (!turbulence.isEmpty() && !turbulence.contains(TurbulenceModule::model(region)))
      region.values[QStringLiteral("turbulence.model")] =
          turbulence.contains(QStringLiteral("kOmegaSST")) ? QStringLiteral("kOmegaSST") : turbulence.first();
    const QStringList rheology = allowedRheologyModels(*definition);
    if (!rheology.isEmpty() && !rheology.contains(RheologyModule::model(region)))
      region.values[QStringLiteral("rheology.model")] = rheology.first();
    m_project->setRegions(regions);
  }
  m_project->setSolver(id);
  if (m_project->hasProject())
    m_project->saveProject();
  emit regionChanged();
  return true;
}

void PhysicsSetup::setRegionValue(const QString &key, const QVariant &value) {
  QVector<Region> regions = m_project->caseModel().regions;
  if (regions.first().values.value(key) == value)
    return;
  regions.first().values[key] = value;
  m_project->setRegions(regions);
  if (m_project->hasProject())
    m_project->saveProject();
  emit regionChanged();
  // What the solver needs follows the settings: its fields, for one
  emit solverChanged();
}

QStringList PhysicsSetup::bcTypes(const QString &field) const {
  const auto instance = createSolver();
  return instance ? instance->validBcTypes(field) : QStringList();
}
