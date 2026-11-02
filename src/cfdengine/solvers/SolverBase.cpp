#include "SolverBase.h"

#include "ForkAdapter.h"
#include "modules/FieldFile.h"

SolverBase::SolverBase(SolverDefinition definition, Modules modules, std::map<QString, Modules> regionModules,
                       const IForkAdapter &adapter, const SolverDefinition *initDefinition)
    : m_definition(std::move(definition)), m_modules(std::move(modules)), m_regionModules(std::move(regionModules)),
      m_adapter(adapter), m_initDefinition(initDefinition) {}

QVector<const IPhysicsModule *> SolverBase::modules() const {
  QVector<const IPhysicsModule *> list;
  for (const auto &module : m_modules)
    list << module.get();
  for (const auto &[type, modules] : m_regionModules) {
    for (const auto &module : modules)
      list << module.get();
  }
  return list;
}

QVector<const IPhysicsModule *> SolverBase::modulesFor(const Region &region) const {
  const auto it = m_regionModules.find(region.type);
  if (it == m_regionModules.end()) {
    QVector<const IPhysicsModule *> list;
    for (const auto &module : m_modules)
      list << module.get();
    return list;
  }
  QVector<const IPhysicsModule *> list;
  for (const auto &module : it->second)
    list << module.get();
  return list;
}

QStringList SolverBase::requiredFields(const Region &region) const {
  QStringList fields, replaced;
  for (const IPhysicsModule *module : modulesFor(region)) {
    replaced += module->replacedFields(region);
    for (const FieldSpec &field : module->fields(region)) {
      if (!fields.contains(field.name))
        fields << field.name;
    }
  }
  for (const QString &field : replaced)
    fields.removeAll(field);
  return fields;
}

QStringList SolverBase::validBcTypes(const QString &field) const {
  QStringList types;
  for (const IPhysicsModule *module : modules()) {
    for (const QString &type : module->bcTypes(field)) {
      if (!types.contains(type))
        types << type;
    }
  }
  return types;
}

QStringList SolverBase::uiSections() const {
  QStringList sections;
  for (const IPhysicsModule *module : modules()) {
    for (const QString &section : module->uiSections()) {
      if (!sections.contains(section))
        sections << section;
    }
  }
  return sections + familySections() + QStringList{QStringLiteral("run")};
}

QList<Issue> SolverBase::validateFamily(const CaseModel &model) const {
  QList<Issue> issues;
  if (model.regions.size() != 1)
    issues << Issue::error(QStringLiteral("%1 solves one region; this case has %2.")
                               .arg(m_definition.id)
                               .arg(model.regions.size()));
  return issues;
}

QList<Issue> SolverBase::validate(const CaseModel &model) const {
  QList<Issue> issues = validateFamily(model);
  if (m_adapter.solverCommand(m_definition).program.isEmpty())
    issues << Issue::error(QStringLiteral("%1 has no executable for this OpenFOAM distribution.").arg(m_definition.id));
  for (const IPhysicsModule *module : modules())
    issues += module->validate(model);
  // What the settings choose must be something the solver supports here
  for (const Region &region : model.regions) {
    for (const IPhysicsModule *module : modulesFor(region)) {
      const QMap<QString, QString> chosen = module->facetTags(region);
      for (auto it = chosen.cbegin(); it != chosen.cend(); ++it) {
        if (m_definition.tags.value(it.key()).contains(it.value()))
          continue;
        if (m_definition.limited.value(it.key()).contains(it.value()) &&
            m_adapter.supports(m_definition.limitedFeature(it.key(), it.value())))
          continue;
        issues << Issue::error(QStringLiteral("%1 does not support %2 %3 here.").arg(m_definition.id, it.value(), it.key()),
                               it.key());
      }
    }
  }
  return issues;
}

int SolverBase::processors(const CaseModel &model) {
  return qMax(1, model.runControls.value(QStringLiteral("processors"), 1).toInt());
}

QList<Issue> SolverBase::generateCommon(const CaseModel &model, DictBuilder &builder) const {
  const bool isSteady = steady();
  DictNode &control = builder.file(QStringLiteral("system/controlDict"), QStringLiteral("dictionary"), QStringLiteral("system")).root;
  for (const auto &[key, value] : m_adapter.applicationEntries(m_definition))
    control.set(key, value);
  const QVariantMap &controls = model.runControls;
  control.set(QStringLiteral("startFrom"), QStringLiteral("startTime"))
      .set(QStringLiteral("startTime"), 0)
      .set(QStringLiteral("stopAt"), QStringLiteral("endTime"))
      .set(QStringLiteral("endTime"), controls.value(QStringLiteral("endTime"), isSteady ? 2000 : 1).toDouble())
      .set(QStringLiteral("deltaT"), controls.value(QStringLiteral("deltaT"), isSteady ? 1 : 1e-3).toDouble())
      .set(QStringLiteral("writeControl"), isSteady ? QStringLiteral("timeStep") : QStringLiteral("adjustableRunTime"))
      .set(QStringLiteral("writeInterval"), controls.value(QStringLiteral("writeInterval"), isSteady ? 100 : 0.1).toDouble())
      .set(QStringLiteral("purgeWrite"), 0)
      .set(QStringLiteral("writeFormat"), QStringLiteral("ascii"))
      .set(QStringLiteral("writePrecision"), 6)
      .set(QStringLiteral("writeCompression"), QStringLiteral("off"))
      .set(QStringLiteral("timeFormat"), QStringLiteral("general"))
      .set(QStringLiteral("timePrecision"), 6)
      .set(QStringLiteral("runTimeModifiable"), QStringLiteral("true"));

  const int count = processors(model);
  if (count > 1) {
    // Along x only: a mesh-aware split comes with parallel runs from the UI
    DictNode &decompose = builder.file(QStringLiteral("system/decomposeParDict"), QStringLiteral("dictionary"), QStringLiteral("system")).root;
    decompose.set(QStringLiteral("numberOfSubdomains"), count).set(QStringLiteral("method"), QStringLiteral("hierarchical"));
    decompose.sub(QStringLiteral("coeffs")).set(QStringLiteral("n"), QStringLiteral("(%1 1 1)").arg(count));
  }

  for (const Region &region : model.regions) {
    DictNode &schemes = builder.file(regionFile(model, region, QStringLiteral("system/fvSchemes")), QStringLiteral("dictionary"), QStringLiteral("system")).root;
    schemes.sub(QStringLiteral("ddtSchemes")).set(QStringLiteral("default"), isSteady ? QStringLiteral("steadyState") : QStringLiteral("Euler"));
    schemes.sub(QStringLiteral("gradSchemes")).set(QStringLiteral("default"), QStringLiteral("Gauss linear"));
    schemes.sub(QStringLiteral("divSchemes")).set(QStringLiteral("default"), QStringLiteral("none"));
    schemes.sub(QStringLiteral("laplacianSchemes")).set(QStringLiteral("default"), QStringLiteral("Gauss linear corrected"));
    schemes.sub(QStringLiteral("interpolationSchemes")).set(QStringLiteral("default"), QStringLiteral("linear"));
    schemes.sub(QStringLiteral("snGradSchemes")).set(QStringLiteral("default"), QStringLiteral("corrected"));
    builder.file(regionFile(model, region, QStringLiteral("system/fvSolution")), QStringLiteral("dictionary"), QStringLiteral("system"))
        .root.sub(QStringLiteral("solvers"));
  }
  return {};
}

QList<Issue> SolverBase::generate(const CaseModel &model, DictBuilder &builder) const {
  QList<Issue> issues = validate(model);
  if (!hasErrors(issues)) {
    issues += generateCommon(model, builder);
    for (const Region &region : model.regions) {
      for (const IPhysicsModule *module : modulesFor(region))
        issues += module->contribute(model, region, builder, m_adapter);
      issues += generateAlgorithm(model, region, builder);
    }
  }
  // Nothing partial: a case with an error is not written at all
  if (hasErrors(issues))
    builder.clear();
  return issues;
}

QList<Command> SolverBase::runSteps(const CaseModel &model) const {
  QList<Command> steps;
  if (m_initDefinition && model.runControls.value(QStringLiteral("initializeFlow")).toBool())
    steps << m_adapter.solverCommand(*m_initDefinition);
  for (const Region &region : model.regions) {
    for (const IPhysicsModule *module : modulesFor(region))
      steps += module->preSteps(region);
  }
  steps += meshSteps(model);
  // Pre-steps run on the whole case, before it is split
  for (Command &step : steps)
    step.parallelizable = false;

  const int count = processors(model);
  if (count > 1)
    steps << Command{QStringLiteral("decomposePar"), {QStringLiteral("-force")}, {}, false};
  Command solver = m_adapter.solverCommand(m_definition);
  if (count > 1)
    solver.arguments << QStringLiteral("-parallel");
  else
    solver.parallelizable = false;
  steps << solver;
  if (count > 1)
    steps << Command{QStringLiteral("reconstructPar"), {}, {}, false};
  return steps;
}

QList<LogPattern> SolverBase::logPatterns() const {
  QList<LogPattern> patterns = {
      {QStringLiteral("time"), QStringLiteral(R"(^Time = (\S+))")},
      {QStringLiteral("residual"),
       QStringLiteral(R"(Solving for (\S+), Initial residual = ([-+0-9.eE]+), Final residual = ([-+0-9.eE]+), No Iterations (\d+))")},
      {QStringLiteral("continuity"),
       QStringLiteral(R"(time step continuity errors : sum local = ([-+0-9.eE]+), global = ([-+0-9.eE]+))")}};
  if (!steady())
    patterns << LogPattern{QStringLiteral("courant"), QStringLiteral(R"(Courant Number mean: ([-+0-9.eE]+) max: ([-+0-9.eE]+))")};
  return patterns;
}
