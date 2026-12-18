#include "cfdengine/WriteSettings.h"
#include "SolverBase.h"

#include "../ResidualHistory.h"

#include "BlueprintInterpreter.h"
#include "Condition.h"
#include "DictTemplate.h"
#include "FieldWriter.h"
#include "ForkAdapter.h"
#include "ICaseLayout.h"
#include "InitializationWriter.h"
#include "NumericsOverrides.h"
#include "catalog/Catalog.h"

#include <QJsonArray>

#include <algorithm>

namespace {

void copyEntries(const DictNode &from, DictNode &to) {
  for (const DictNode::Entry &entry : from.entries()) {
    if (entry.dict)
      copyEntries(*entry.dict, to.sub(entry.key));
    else
      to.set(entry.key, entry.value);
  }
}

} // namespace

SolverBase::SolverBase(SolverDefinition definition, std::map<QString, std::unique_ptr<IPhysicsModule>> modules,
                       const IForkAdapter &adapter, const Catalog &catalog, const SolverDefinition *initDefinition)
    : m_definition(std::move(definition)), m_modules(std::move(modules)), m_adapter(adapter), m_catalog(catalog),
      m_initDefinition(initDefinition) {}

EffectiveCase SolverBase::interpret(const CaseSetup &setup) const {
  return BlueprintInterpreter(m_catalog, &m_adapter).interpret(m_definition, setup);
}

QList<Issue> SolverBase::validate(const EffectiveCase &effective) const {
  QList<Issue> issues = effective.issues;
  if (m_adapter.solverCommand(m_definition).program.isEmpty())
    issues << Issue::error(QStringLiteral("%1 has no executable for this OpenFOAM distribution.").arg(m_definition.id));
  issues += validateFamily(effective);
  for (const EffectiveRegion &region : effective.regions) {
    for (const QString &id : region.modules) {
      const auto it = m_modules.find(id);
      if (it == m_modules.end())
        issues << Issue::error(QStringLiteral("No physics module %1.").arg(id));
      else
        issues += it->second->validate(region);
    }
  }
  return issues;
}

int SolverBase::processors(const EffectiveCase &effective) {
  return qMax(1, effective.caseValue(QStringLiteral("run/processors"), 1).toInt());
}

QList<Issue> SolverBase::generateCommon(const EffectiveCase &effective, const ICaseLayout &layout, DictBuilder &builder) const {
  const bool isSteady = steady();
  const auto timeValue = [&](const QString &key, double fallback) {
    return effective.caseValue(QStringLiteral("time/") + key, fallback).toDouble();
  };
  DictNode &control = builder.file(layout.pathFor(CaseFile::controlDict()), QStringLiteral("dictionary"),
                                   CaseFile::location(CaseFile::controlDict()))
                          .root;
  for (const auto &[key, value] : m_adapter.applicationEntries(m_definition))
    control.set(key, value);
  if (layout.multiRegion()) {
    QList<QPair<QString, QString>> regions;
    for (const EffectiveRegion &region : effective.regions)
      regions.append({region.name, region.type});
    for (const auto &[name, solver] : m_adapter.regionSolvers(regions))
      control.sub(QStringLiteral("regionSolvers")).set(name, solver);
  }
  // The latest time, so a run goes on from its last write, in STORM or out of it; a run
  // from the start deletes the times first
  control.set(QStringLiteral("startFrom"), effective.caseValue(QStringLiteral("time/startFrom"), QStringLiteral("latestTime")).toString())
      .set(QStringLiteral("startTime"), 0)
      .set(QStringLiteral("stopAt"), QStringLiteral("endTime"))
      .set(QStringLiteral("endTime"), timeValue(QStringLiteral("endTime"), isSteady ? 2000 : 1))
      .set(QStringLiteral("deltaT"), timeValue(QStringLiteral("deltaT"), isSteady ? 1 : 1e-3))
      // Writes at the interval's times: adjusting the step to land on them where the
      // solver adjusts it, else at the first step past each (icoFoam/cavity writes by step)
      .set(QStringLiteral("writeControl"), isSteady                              ? QStringLiteral("timeStep")
                                           : m_definition.adjustableTimeStep() ? QStringLiteral("adjustableRunTime")
                                                                               : QStringLiteral("runTime"))
      .set(QStringLiteral("writeInterval"), timeValue(QStringLiteral("writeInterval"), isSteady ? 100 : 0.1));
  // The project's write settings, which meshing's controlDict has too
  const WriteSettings::Lookup lookup = [&effective](const QString &path) {
    return effective.caseValues.value(path, QJsonValue(QJsonValue::Undefined));
  };
  for (const auto &[key, value] : WriteSettings::entries(lookup))
    control.set(key, value);

  // Each equation's initial residual at every step, kept in postProcessing, so the plot
  // of a run continued from its latest time goes on from the runs before (ResidualHistory)
  // A multi-region case has one for each region, residuals_<region>, which names it
  for (const EffectiveRegion &region : effective.regions) {
    if (!layout.multiRegion() && &region != &effective.regions.first())
      break;
    // By the equations solved: a buoyant solver's h and p_rgh, not T and p
    QStringList fields;
    for (const QString &field : region.fieldNames()) {
      const QString equation = region.equationOf(field);
      if (!equation.isEmpty() && field != QLatin1String("nut") && field != QLatin1String("alphat") && !fields.contains(equation))
        fields << equation;
    }
    const QString name = layout.multiRegion() ? ResidualHistory::functionName() + QLatin1Char('_') + region.name
                                              : ResidualHistory::functionName();
    DictNode &residuals = control.sub(QStringLiteral("functions")).sub(name);
    for (const auto &[key, value] : m_adapter.keywordEntries(QStringLiteral("residuals.type"), {}))
      residuals.set(key, value);
    for (const auto &[key, value] : m_adapter.keywordEntries(QStringLiteral("libs"), QStringLiteral("utilityFunctionObjects")))
      residuals.set(key, value);
    if (layout.multiRegion())
      residuals.set(QStringLiteral("region"), region.name);
    residuals.set(QStringLiteral("fields"), QStringLiteral("(%1)").arg(fields.join(QLatin1Char(' '))));
  }

  const int count = processors(effective);
  if (count > 1) {
    // Along x only, for now. hierarchicalCoeffs with its order is what Foundation 12
    // reads (its tutorials; it refuses ESI's plain "coeffs"), and v2606 reads it too. A
    // multi-region case has one for the case and one for each region, as
    // decomposePar -allRegions reads them (multiRegionHeaterRadiation)
    QStringList regions = {QString()};
    if (layout.multiRegion()) {
      for (const EffectiveRegion &region : effective.regions)
        regions << region.name;
    }
    for (const QString &region : regions) {
      const QString path = layout.pathFor(CaseFile::decomposeParDict(), region);
      DictNode &decompose = builder.file(path, QStringLiteral("dictionary"), CaseFile::location(path)).root;
      decompose.set(QStringLiteral("numberOfSubdomains"), count).set(QStringLiteral("method"), QStringLiteral("hierarchical"));
      decompose.sub(QStringLiteral("hierarchicalCoeffs"))
          .set(QStringLiteral("n"), QStringLiteral("(%1 1 1)").arg(count))
          .set(QStringLiteral("order"), QStringLiteral("xyz"));
    }
  }

  // Which regions are fluid and which solid, where the fork reads it from a file
  const QString regionProperties = m_adapter.name(ForkName::RegionPropertiesDict);
  if (layout.multiRegion() && !regionProperties.isEmpty()) {
    QStringList lines;
    for (const QString &type : {QStringLiteral("fluid"), QStringLiteral("solid")}) {
      QStringList names;
      for (const EffectiveRegion &region : effective.regions) {
        if (region.type == type)
          names << region.name;
      }
      lines << QStringLiteral("%1 (%2)").arg(type, names.join(QLatin1Char(' ')));
    }
    builder.file(layout.pathFor(regionProperties), QStringLiteral("dictionary"), CaseFile::location(regionProperties))
        .root.setList(QStringLiteral("regions"), lines);
  }

  for (const EffectiveRegion &region : effective.regions) {
    const QString schemesPath = layout.pathFor(CaseFile::fvSchemes(), region.name);
    DictNode &schemes = builder.file(schemesPath, QStringLiteral("dictionary"), CaseFile::location(schemesPath)).root;
    schemes.sub(QStringLiteral("ddtSchemes")).set(QStringLiteral("default"), isSteady ? QStringLiteral("steadyState") : QStringLiteral("Euler"));
    schemes.sub(QStringLiteral("gradSchemes")).set(QStringLiteral("default"), QStringLiteral("Gauss linear"));
    // Steady: any term no module names is bounded upwind, as with the convection terms
    schemes.sub(QStringLiteral("divSchemes"))
        .set(QStringLiteral("default"), isSteady ? QStringLiteral("bounded Gauss upwind") : QStringLiteral("none"));
    schemes.sub(QStringLiteral("laplacianSchemes")).set(QStringLiteral("default"), QStringLiteral("Gauss linear corrected"));
    schemes.sub(QStringLiteral("interpolationSchemes")).set(QStringLiteral("default"), QStringLiteral("linear"));
    schemes.sub(QStringLiteral("snGradSchemes")).set(QStringLiteral("default"), QStringLiteral("corrected"));
    const QString solutionPath = layout.pathFor(CaseFile::fvSolution(), region.name);
    builder.file(solutionPath, QStringLiteral("dictionary"), CaseFile::location(solutionPath)).root.sub(QStringLiteral("solvers"));
  }
  return {};
}

DictTemplate::Vars SolverBase::addonVars(const EffectiveRegion &region, const EffectiveAddon &addon) const {
  // A parameter may default to the region's material, such as its density
  DictTemplate::Vars vars{{QStringLiteral("item"), addon.item},
                          {QStringLiteral("materialRho"), DictTemplate::foamValue(region.material.value(QStringLiteral("rho")).toDouble(1))}};
  // The phase fractions the region solves, ${phaseFractions}: interFoam's first phase's,
  // multiphaseInterFoam's every phase's
  QStringList fractions;
  if (const EffectiveCollection *phases = region.collection(QStringLiteral("phases"))) {
    for (const QString &phase : phases->itemNames()) {
      if (region.hasField(QStringLiteral("alpha.") + phase))
        fractions << QStringLiteral("alpha.") + phase;
    }
  }
  vars.insert(QStringLiteral("phaseFractions"), QStringLiteral("(%1)").arg(fractions.join(QLatin1Char(' '))));
  for (auto it = addon.params.begin(); it != addon.params.end(); ++it)
    vars.insert(it.key(), DictTemplate::fill(DictTemplate::foamValue(it.value()), vars));
  for (const QJsonValue &paramValue : m_catalog.addon(addon.addon).value(QStringLiteral("params")).toArray()) {
    const QJsonObject param = paramValue.toObject();
    const QString key = param.value(QStringLiteral("key")).toString();
    const QString type = param.value(QStringLiteral("type")).toString();
    // A field's kind, ${fieldKind}: Foundation's minimum of a vector is its minMag
    if (type == QLatin1String("field")) {
      const EffectiveField *field = region.field(addon.params.value(key).toString());
      vars.insert(key + QStringLiteral("Kind"), field ? field->kind() : QString());
    }
    // The values another monitor stores, ${monitorResults}, which valueAverage averages
    if (type == QLatin1String("monitor")) {
      QStringList results;
      for (const EffectiveAddon &source : region.addons) {
        if (source.item != addon.params.value(key).toString() || &source == &addon)
          continue;
        // Only a monitor with results, so two averages cannot name each other forever
        const QJsonArray names = m_catalog.addon(source.addon).value(QStringLiteral("monitor")).toObject().value(QStringLiteral("results")).toArray();
        if (names.isEmpty())
          continue;
        const DictTemplate::Vars sourceVars = addonVars(region, source);
        for (const QJsonValue &result : names)
          results << DictTemplate::fill(result.toString(), sourceVars);
      }
      vars.insert(key + QStringLiteral("Results"), QStringLiteral("(%1)").arg(results.join(QLatin1Char(' '))));
    }
  }
  return vars;
}

QList<Issue> SolverBase::writeAddons(const EffectiveRegion &region, const ICaseLayout &layout, DictBuilder &builder) const {
  QList<Issue> issues;
  // Those that read others' results, such as valueAverage, after them: function objects
  // run in the order controlDict lists them
  QVector<const EffectiveAddon *> ordered;
  for (const bool last : {false, true}) {
    for (const EffectiveAddon &addon : region.addons) {
      if ((m_catalog.addon(addon.addon).value(QStringLiteral("order")).toString() == QLatin1String("last")) == last)
        ordered << &addon;
    }
  }
  for (const EffectiveAddon *addonPointer : ordered) {
    const EffectiveAddon &addon = *addonPointer;
    const DictTemplate::Vars vars = addonVars(region, addon);
    for (const QJsonValue &contributionValue : m_catalog.addon(addon.addon).value(QStringLiteral("contributes")).toArray()) {
      const QJsonObject contribution = contributionValue.toObject();
      // A contribution for some forks only, where the function objects differ
      const QJsonArray forks = contribution.value(QStringLiteral("forks")).toArray();
      if (!forks.isEmpty() && !forks.contains(QJsonValue(m_adapter.forkKey())))
        continue;
      // Or for some of its settings only, such as a total or a volumetric heat source
      if (!conditionHolds(contribution.value(QStringLiteral("when")).toObject(),
                          [&addon](const QString &key) { return addon.params.value(key); }))
        continue;
      const QString target = contribution.value(QStringLiteral("target")).toString();
      const QString logical = m_adapter.targetFile(target);
      if (logical.isEmpty()) {
        issues << Issue::error(QStringLiteral("%1: no file for %2 in this OpenFOAM.").arg(addon.item, target));
        continue;
      }
      // controlDict is the case's; the others are the region's
      const QString path = layout.pathFor(logical, target == QLatin1String("controlDict") ? QString() : region.name);
      DictNode &root = builder.file(path, QStringLiteral("dictionary"), CaseFile::location(logical)).root;
      DictNode &node = DictTemplate::nodeAt(root, DictTemplate::fill(contribution.value(QStringLiteral("path")).toString(), vars));
      DictTemplate::render(contribution.value(QStringLiteral("entries")).toObject(), vars, node, m_adapter);
      // A multi-region case's function objects each name their region (v2606's
      // chtMultiRegion tutorials), and write to postProcessing/<region>/<name>
      if (layout.multiRegion() && target == QLatin1String("controlDict"))
        node.set(QStringLiteral("region"), region.name);
    }
  }
  return issues;
}

QList<Issue> SolverBase::write(const EffectiveCase &effective, DictBuilder &builder) const {
  QList<Issue> issues;
  const auto layout = ICaseLayout::create(effective.layout);
  issues += generateCommon(effective, *layout, builder);
  for (const EffectiveRegion &region : effective.regions) {
    const ModuleContext context{effective, region, *layout, m_adapter, builder, steady()};
    for (const QString &id : region.modules) {
      const auto it = m_modules.find(id);
      if (it != m_modules.end())
        issues += it->second->contribute(context);
    }
    issues += writeAddons(region, *layout, builder);
    issues += FieldWriter::write(region, m_catalog, *layout, m_adapter, builder);
    issues += InitializationWriter::writeSetFields(region, *layout, m_adapter, builder);
  }
  issues += InitializationWriter::writeTopoSet(effective, *layout, m_adapter, builder);
  // The user's numerics: before the algorithm, whose PIMPLE copies each solver to its
  // Final, and again after, over what the algorithm sets itself
  for (const EffectiveRegion &region : effective.regions)
    NumericsOverrides::apply(region, *layout, builder);
  for (const EffectiveRegion &region : effective.regions)
    issues += generateAlgorithm(effective, ModuleContext{effective, region, *layout, m_adapter, builder, steady()});
  // potentialFoam reads the same fvSolution: its velocity potential Phi is solved as p is
  // (motorBike's "Phi { $p; }"), with non-orthogonal correctors of its own
  if (initializesFlow(effective) && !effective.regions.isEmpty()) {
    DictNode &solution = builder.file(layout->pathFor(CaseFile::fvSolution(), effective.regions.first().name)).root;
    DictNode &solvers = solution.sub(QStringLiteral("solvers"));
    if (const DictNode *p = solvers.child(QStringLiteral("p")); p && !solvers.child(QStringLiteral("Phi")))
      copyEntries(*p, solvers.sub(QStringLiteral("Phi")));
    const int correctors = std::max(0, effective.caseValue(QStringLiteral("run/potentialFlowCorrectors"), 10).toInt(10));
    solution.sub(QStringLiteral("potentialFlow")).setDefault(QStringLiteral("nNonOrthogonalCorrectors"), correctors);
  }
  for (const EffectiveRegion &region : effective.regions)
    NumericsOverrides::apply(region, *layout, builder);
  // The starting fields as STORM writes them go to 0.orig when a run rewrites 0
  if (restoresInitialFields(effective)) {
    for (const QString &path : builder.paths()) {
      if (path.startsWith(CaseFile::initialTime() + QLatin1Char('/')))
        builder.rename(path, CaseFile::originalField(path));
    }
  }
  return issues;
}

bool SolverBase::initializesFlow(const EffectiveCase &effective) const {
  return m_initDefinition && effective.caseValue(QStringLiteral("run/initializeFlow")).toBool();
}

bool SolverBase::restoresInitialFields(const EffectiveCase &effective) const {
  if (initializesFlow(effective))
    return true;
  if (effective.initializationTool == QLatin1String("setFields")) {
    for (const EffectiveRegion &region : effective.regions) {
      if (!region.initialization.isEmpty())
        return true;
    }
  }
  for (const Blueprint::StepSpec &spec : m_definition.blueprint.steps) {
    const QString stage = spec.command.isEmpty() ? m_catalog.step(spec.id).value(QStringLiteral("stage")).toString() : spec.stage;
    if (stage == QLatin1String("init"))
      return true;
  }
  return false;
}

QList<Issue> SolverBase::generate(const EffectiveCase &effective, DictBuilder &builder) const {
  QList<Issue> issues = validate(effective);
  if (!hasErrors(issues))
    issues += write(effective, builder);
  // Nothing partial: a case with an error is not written at all
  if (hasErrors(issues))
    builder.clear();
  return issues;
}

QList<Issue> SolverBase::preview(const EffectiveCase &effective, DictBuilder &builder) const {
  return validate(effective) + write(effective, builder);
}

QString SolverBase::meshPatchType(const QString &role) {
  if (role == QLatin1String("wall"))
    return QStringLiteral("wall");
  if (role == QLatin1String("inlet") || role == QLatin1String("outlet") || role == QLatin1String("opening"))
    return QStringLiteral("patch");
  static const QStringList kConstraints = {QStringLiteral("empty"), QStringLiteral("symmetry"), QStringLiteral("symmetryPlane"),
                                           QStringLiteral("wedge")};
  return kConstraints.contains(role) ? role : QString();
}

StepPipeline SolverBase::pipeline(const EffectiveCase &effective, const QList<Command> &meshCommands) const {
  StepPipeline steps;
  const auto layout = ICaseLayout::create(effective.layout);
  // What the case's files would be, for each step's inputs
  DictBuilder files;
  preview(effective, files);

  for (int i = 0; i < meshCommands.size(); ++i) {
    Command command = meshCommands[i];
    command.parallelizable = false;
    steps.add({QStringLiteral("mesh:%1:%2").arg(i).arg(command.program), QStringLiteral("mesh"), command, {}, {}});
  }

  const auto catalogStep = [&](const QString &id, const QString &stepId, const QString &region, const QStringList &extraInputs,
                               const QString &stage = {}) {
    const QJsonObject step = m_catalog.step(id);
    Command command{step.value(QStringLiteral("command")).toString(), {}, {}, false};
    for (const QJsonValue &argument : step.value(QStringLiteral("args")).toArray())
      command.arguments << argument.toString();
    if (!region.isEmpty() && layout->multiRegion())
      command.arguments << QStringLiteral("-region") << region;
    QStringList inputs;
    for (const QJsonValue &input : step.value(QStringLiteral("inputs")).toArray())
      inputs << layout->pathFor(input.toString(), region);
    steps.add({stepId, stage.isEmpty() ? step.value(QStringLiteral("stage")).toString() : stage, command, inputs + extraInputs, {}});
  };

  // Each patch's type in the mesh as its role needs it: wall functions need a wall, and
  // an empty or symmetry condition a patch of that type. Meshing names patches without
  // knowing their roles, so this runs before each run; a cyclic needs its neighbour
  // and is left as the mesh has it. A multi-region case's are in each region's mesh
  // (constant/<region>/polyMesh), its interfaces mappedWall as splitMeshRegions makes them.
  const bool multiRegion = layout->multiRegion();
  for (const EffectiveRegion &region : effective.regions) {
    for (const EffectivePatch &patch : region.patches) {
      const QString type = meshPatchType(patch.role);
      if (type.isEmpty())
        continue;
      steps.add({QStringLiteral("patchType:") + (multiRegion ? region.name + QLatin1Char('/') : QString()) + patch.name,
                 // A region's mesh exists once splitMeshRegions (stage regions) has run
                 multiRegion ? QStringLiteral("init") : QStringLiteral("patches"),
                 Command{QStringLiteral("foamDictionary"),
                         {layout->pathFor(CaseFile::boundary(), multiRegion ? region.name : QString()), QStringLiteral("-entry"),
                          QStringLiteral("entry0/%1/type").arg(patch.name), QStringLiteral("-set"), type},
                         {},
                         false},
                 {},
                 {}});
    }
  }

  // A multi-region case's zones are made in each region's mesh, once it is split: in the
  // whole mesh, splitMeshRegions would take them for regions
  for (const EffectiveRegion &region : effective.regions) {
    if (!InitializationWriter::needsTopoSet(region))
      continue;
    if (multiRegion)
      catalogStep(QStringLiteral("topoSet"), QStringLiteral("topoSet:") + region.name, region.name, {}, QStringLiteral("init"));
    else
      catalogStep(QStringLiteral("topoSet"), QStringLiteral("topoSet"), {}, {});
  }
  // 0 as STORM wrote it, from 0.orig, before the first step that rewrites it; its inputs
  // are every starting field, so a changed one makes the run start again from here
  const bool restores = restoresInitialFields(effective);
  if (restores) {
    QStringList originals;
    for (const QString &path : files.paths()) {
      if (path.startsWith(CaseFile::originalInitialTime() + QLatin1Char('/')))
        originals << path;
    }
    steps.add({QStringLiteral("restoreInitialFields"), QStringLiteral("init"),
               Command{Command::restoreInitialFields(), {}, {}, false}, originals, {}});
  }
  // A field's file as this case writes it
  const auto fieldFile = [&layout, restores](const QString &name, const QString &region) {
    const QString path = layout->pathFor(CaseFile::field(name), region);
    return restores ? CaseFile::originalField(path) : path;
  };
  for (const Blueprint::StepSpec &spec : m_definition.blueprint.steps) {
    if (spec.command.isEmpty()) {
      catalogStep(spec.id, spec.id, {}, {});
      continue;
    }
    QStringList inputs;
    for (const QString &input : spec.inputs)
      inputs << layout->pathFor(input);
    steps.add({spec.id, spec.stage, Command{spec.command, spec.arguments, {}, false}, inputs, {}});
  }

  if (initializesFlow(effective)) {
    Command command = m_adapter.solverCommand(*m_initDefinition);
    command.parallelizable = false;
    QStringList inputs;
    if (!effective.regions.isEmpty()) {
      const QString region = effective.regions.first().name;
      // p's patches give the velocity potential's conditions
      inputs << layout->pathFor(CaseFile::fvSolution(), region) << fieldFile(QStringLiteral("U"), region)
             << fieldFile(QStringLiteral("p"), region);
    }
    steps.add({command.program, QStringLiteral("init"), command, inputs, {}});
  }
  if (effective.initializationTool == QLatin1String("setFields")) {
    for (const EffectiveRegion &region : effective.regions) {
      if (region.initialization.isEmpty())
        continue;
      // setFields changes the fields it sets, so their files are its inputs too
      QStringList fields;
      for (const InitializationItem &item : region.initialization) {
        for (auto it = item.values.cbegin(); it != item.values.cend(); ++it) {
          const QString path = fieldFile(it.key(), region.name);
          if (!fields.contains(path))
            fields << path;
        }
      }
      catalogStep(QStringLiteral("setFields"),
                  layout->multiRegion() ? QStringLiteral("setFields:") + region.name : QStringLiteral("setFields"),
                  region.name, fields);
    }
  }

  const int count = processors(effective);
  const QStringList allRegions = layout->multiRegion() ? QStringList{QStringLiteral("-allRegions")} : QStringList();
  if (count > 1)
    steps.add({QStringLiteral("decomposePar"), QStringLiteral("decompose"),
               Command{QStringLiteral("decomposePar"), QStringList{QStringLiteral("-force")} + allRegions, {}, false},
               {layout->pathFor(CaseFile::decomposeParDict())}, {}});
  Command solver = m_adapter.solverCommand(m_definition);
  if (count > 1)
    solver.arguments << QStringLiteral("-parallel");
  else
    solver.parallelizable = false;
  steps.add({QStringLiteral("solve"), QStringLiteral("solve"), solver, files.paths(), {}});
  // A mesh refined as it runs changes from time to time: each time's mesh first, where the
  // fork's reconstructPar does not rebuild it
  bool meshChanges = false;
  for (const EffectiveRegion &region : effective.regions)
    meshChanges = meshChanges || region.option(QStringLiteral("vof"), QStringLiteral("refineInterface")).toBool();
  if (count > 1 && meshChanges && m_adapter.supports(QStringLiteral("reconstruct:changingMesh")))
    steps.add({QStringLiteral("reconstructParMesh"), QStringLiteral("post"),
               Command{QStringLiteral("reconstructParMesh"), allRegions, {}, false}, {}, {}});
  if (count > 1)
    steps.add({QStringLiteral("reconstructPar"), QStringLiteral("post"), Command{QStringLiteral("reconstructPar"), allRegions, {}, false},
               {}, {}});
  steps.hashInputs(files);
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
