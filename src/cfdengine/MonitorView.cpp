#include "MonitorView.h"

#include "../ProjectManager.h"
#include "FieldSymbols.h"
#include "PhysicsSetup.h"
#include "PlotPalette.h"
#include "SimulationRunner.h"
#include "solvers/BlueprintInterpreter.h"
#include "solvers/DictTemplate.h"
#include "solvers/SolverRegistry.h"
#include "solvers/catalog/Catalog.h"
#include "solvers/scope/ScopePath.h"

#include <QJsonArray>
#include <QRegularExpression>

#include <algorithm>

namespace {

// The order of the graphs, by what they watch
const QStringList kGroups = {QStringLiteral("points"), QStringLiteral("patches"), QStringLiteral("forces"),
                             QStringLiteral("fields"), QStringLiteral("solution"), QStringLiteral("walls"),
                             QStringLiteral("heat"), QStringLiteral("averages")};

bool matchesAny(const QString &name, const QJsonArray &patterns) {
  for (const QJsonValue &pattern : patterns) {
    const QRegularExpression expression(QRegularExpression::wildcardToRegularExpression(pattern.toString()));
    if (expression.match(name).hasMatch())
      return true;
  }
  return false;
}

// ${param}s of a monitor's text filled with its settings: fields with Greek letters
QString filled(QString text, const QJsonObject &params) {
  for (auto it = params.begin(); it != params.end(); ++it) {
    QString value = DictTemplate::foamValue(it.value());
    if (it.key() == QLatin1String("field"))
      value = fieldSymbol(value);
    text.replace(QStringLiteral("${%1}").arg(it.key()), value);
  }
  return text;
}

} // namespace

MonitorView::MonitorView(ProjectManager *project, PhysicsSetup *physics, SimulationRunner *simulation, QObject *parent)
    : QObject(parent), m_project(project), m_physics(physics), m_simulation(simulation) {
  m_poll.setInterval(1000);
  connect(&m_poll, &QTimer::timeout, this, &MonitorView::readFiles);
  connect(m_physics, &PhysicsSetup::regionChanged, this, &MonitorView::refresh);
  connect(m_physics, &PhysicsSetup::solverChanged, this, &MonitorView::refresh);
  connect(m_project, &ProjectManager::projectOpened, this, &MonitorView::refresh);
  if (m_simulation) {
    connect(m_simulation, &SimulationRunner::stateChanged, this, &MonitorView::onRunState);
    connect(m_simulation, &SimulationRunner::resultsChanged, this, &MonitorView::readFiles);
  }
  refresh();
}

void MonitorView::refresh() {
  QHash<QString, Monitor> monitors;
  // name → (group, addon id), for the order
  QVector<QPair<QPair<int, QString>, QString>> order;
  const CaseSetup &setup = m_project->caseModel().setup;
  if (m_project->hasProject() && m_physics->hasSolver() && !setup.tree.regions.isEmpty()) {
    const EffectiveCase effective = m_physics->effective();
    const Catalog &catalog = m_physics->catalog();
    const SolverDefinition *definition = effective.solver;
    // Every region's monitors: a conjugate heat transfer case has them in each region
    for (const RegionScope &scope : setup.tree.regions) {
    const EffectiveRegion *region = effective.region(scope.name);
    for (const QString &id : catalog.addonIds()) {
      const QJsonObject addon = catalog.addon(id);
      if (addon.value(QStringLiteral("category")).toString() != QLatin1String("monitor"))
        continue;
      const QJsonObject spec = addon.value(QStringLiteral("monitor")).toObject();
      for (const QString &item : scope.items(QStringLiteral("addons.") + id)) {
        Monitor monitor = m_monitors.value(item);
        if (monitor.addon != id)
          monitor = Monitor();
        monitor.name = item;
        monitor.addon = id;
        monitor.region = scope.name;
        monitor.params = {};
        monitor.unavailable.clear();
        monitor.invalid.clear();
        const EffectiveAddon *instance = nullptr;
        for (int i = 0; region && i < region->addons.size(); ++i) {
          if (region->addons.at(i).addon == id && region->addons.at(i).item == item)
            instance = &region->addons.at(i);
        }
        if (instance)
          monitor.params = instance->params;
        else if (region && definition)
          monitor.unavailable = BlueprintInterpreter::addonUnavailableReason(catalog, addon, *definition, *region, &m_physics->adapter());
        if (!instance && monitor.unavailable.isEmpty())
          monitor.unavailable = tr("this solver does not record it.");
        const QString path = ScopePath::item(scope.name, QStringLiteral("addons.") + id, item);
        for (const Issue &issue : effective.issues) {
          if (issue.severity == Issue::Severity::Error && monitor.invalid.isEmpty() &&
              (issue.target == path || issue.target.startsWith(path + QLatin1Char('/'))))
            monitor.invalid = issue.message;
        }
        monitor.dirs = MonitorFiles::directories(spec, item);
        monitor.files.clear();
        for (const QJsonValue &file : spec.value(QStringLiteral("files")).toArray())
          monitor.files << file.toString();
        const QJsonObject log = spec.value(QStringLiteral("log")).toObject();
        monitor.logProgram.clear();
        monitor.logCurves.clear();
        if (!log.isEmpty() && definition) {
          monitor.logProgram = m_physics->adapter().solverCommand(*definition).program;
          monitor.logPattern = QRegularExpression(log.value(QStringLiteral("pattern")).toString());
          for (const QJsonValue &curve : log.value(QStringLiteral("curves")).toArray())
            monitor.logCurves << curve.toString();
        }

        // Its unit, from its field's where it has one: kinematic p is m²/s²
        QString unit = spec.value(QStringLiteral("unit")).toString();
        const QJsonObject byOperation = spec.value(QStringLiteral("unitByOperation")).toObject();
        for (const QString &key : {QStringLiteral("operation"), QStringLiteral("weighting")}) {
          if (byOperation.contains(monitor.params.value(key).toString()))
            unit = byOperation.value(monitor.params.value(key).toString()).toString();
        }
        monitor.fieldUnits.clear();
        if (region) {
          for (const EffectiveField &field : region->fields)
            monitor.fieldUnits.insert(field.name, field.spec.value(QStringLiteral("unit")).toString());
          if (const EffectiveField *field = region->field(monitor.params.value(QStringLiteral("field")).toString()))
            unit.replace(QStringLiteral("${field}"), field->spec.value(QStringLiteral("unit")).toString());
        }
        monitor.unit = unit;
        monitors.insert(item, monitor);
        order.append({{std::max(0, int(kGroups.indexOf(spec.value(QStringLiteral("group")).toString()))), id}, item});
      }
    }
    }
    // A time average takes the unit of the monitor it averages
    for (Monitor &monitor : monitors) {
      if (monitor.unit == QLatin1String("${monitorUnit}"))
        monitor.unit = monitors.value(monitor.params.value(QStringLiteral("monitor")).toString()).unit;
      // Unresolved, as a field the case lacks; ${fields} is each curve's (curveUnit)
      if (monitor.unit.contains(QLatin1String("${")) && monitor.unit != QLatin1String("${fields}"))
        monitor.unit.clear();
    }
  }
  std::stable_sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
  QStringList names;
  for (const auto &entry : order)
    names << entry.second;
  m_monitors = monitors;
  if (names != m_names) {
    m_names = names;
    emit namesChanged();
  }
  readFiles();
  ++m_revision;
  emit changed();
}

void MonitorView::readFiles() {
  const QString caseDirectory = m_project->caseDirectory();
  bool any = false;
  for (Monitor &monitor : m_monitors) {
    const QJsonObject spec = m_physics->catalog().addon(monitor.addon).value(QStringLiteral("monitor")).toObject();
    if (spec.value(QStringLiteral("output")).toString() != QLatin1String("series"))
      continue;
    const MonitorFiles::Series before = monitor.series;
    if (caseDirectory.isEmpty())
      monitor.series = MonitorFiles::Series();
    else if (!monitor.logProgram.isEmpty())
      monitor.series = monitor.reader.readLogs(caseDirectory, monitor.logProgram, monitor.logPattern, monitor.logCurves);
    else
      monitor.series = monitor.reader.read(caseDirectory, monitor.dirs, std::numeric_limits<double>::infinity(), monitor.files);
    int pointsBefore = 0;
    int pointsNow = 0;
    for (const MonitorFiles::Curve &curve : before.curves)
      pointsBefore += curve.points.size();
    for (const MonitorFiles::Curve &curve : monitor.series.curves)
      pointsNow += curve.points.size();
    any = any || pointsBefore != pointsNow || before.curves.size() != monitor.series.curves.size();
  }
  if (any) {
    ++m_revision;
    emit changed();
  }
}

void MonitorView::onRunState() {
  if (m_simulation->isRunning() && !m_poll.isActive())
    m_poll.start();
  else if (!m_simulation->isRunning())
    m_poll.stop();
  // The last values, and the state: running, recorded, or failed
  readFiles();
  ++m_revision;
  emit changed();
}

QString MonitorView::state(const Monitor &monitor, QString &message) const {
  const QJsonObject spec = m_physics->catalog().addon(monitor.addon).value(QStringLiteral("monitor")).toObject();
  const QString output = spec.value(QStringLiteral("output")).toString();
  if (!monitor.unavailable.isEmpty()) {
    message = tr("Not written: %1").arg(monitor.unavailable);
    return QStringLiteral("unavailable");
  }
  if (!monitor.invalid.isEmpty()) {
    message = monitor.invalid;
    return QStringLiteral("invalid");
  }
  if (output == QLatin1String("surfaces")) {
    message = tr("Written to postProcessing/%1/ at each write time, for ParaView.").arg(monitor.name);
    return QStringLiteral("files");
  }
  if (output == QLatin1String("fields")) {
    message = tr("Written with the results at each write time.");
    return QStringLiteral("files");
  }
  const bool running = m_simulation && m_simulation->isRunning();
  if (!monitor.series.isEmpty()) {
    message = tr("Up to time %1").arg(monitor.series.lastTime());
    return running ? QStringLiteral("running") : QStringLiteral("recorded");
  }
  if (running) {
    message = tr("Waiting for its first values.");
    return QStringLiteral("waiting");
  }
  if (m_simulation && m_simulation->state() == QLatin1String("failed")) {
    message = tr("The last run wrote nothing for it: see the Console for what the solver said.");
    return QStringLiteral("failed");
  }
  message = tr("Recorded as the case runs.");
  return QStringLiteral("pending");
}

QString MonitorView::curveUnit(const Monitor &monitor, const QString &curve) const {
  const QJsonObject spec = m_physics->catalog().addon(monitor.addon).value(QStringLiteral("monitor")).toObject();
  const QJsonObject curveUnits = spec.value(QStringLiteral("curveUnits")).toObject();
  for (auto it = curveUnits.begin(); it != curveUnits.end(); ++it) {
    if (matchesAny(curve, QJsonArray{it.key()}))
      return it.value().toString();
  }
  // A probe's curves are named by their field first: "U probe 0 magnitude"
  if (monitor.unit == QLatin1String("${fields}"))
    return monitor.fieldUnits.value(curve.section(QLatin1Char(' '), 0, 0));
  return monitor.unit;
}

QVariantMap MonitorView::monitor(const QString &name) const {
  const auto it = m_monitors.constFind(name);
  if (it == m_monitors.cend())
    return {};
  const Monitor &monitor = *it;
  const QJsonObject addon = m_physics->catalog().addon(monitor.addon);
  const QJsonObject spec = addon.value(QStringLiteral("monitor")).toObject();
  const QJsonArray show = spec.value(QStringLiteral("show")).toArray();
  bool anyShown = false;
  for (const MonitorFiles::Curve &curve : monitor.series.curves)
    anyShown = anyShown || matchesAny(curve.name, show);
  QVariantList curves;
  int points = 0;
  QStringList units;
  for (int i = 0; i < monitor.series.curves.size(); ++i) {
    const MonitorFiles::Curve &curve = monitor.series.curves.at(i);
    const QString unit = curveUnit(monitor, curve.name);
    const bool shown = anyShown ? matchesAny(curve.name, show) : !curve.secondary;
    if (shown && !units.contains(unit))
      units << unit;
    points = std::max(points, int(curve.points.size()));
    curves.append(QVariantMap{{QStringLiteral("name"), curve.name},
                              {QStringLiteral("index"), i},
                              {QStringLiteral("color"), plotColor(i)},
                              {QStringLiteral("unit"), unit},
                              {QStringLiteral("shown"), shown},
                              {QStringLiteral("secondary"), curve.secondary},
                              {QStringLiteral("latest"), curve.points.isEmpty() ? QVariant() : QVariant(curve.points.last().y())},
                              {QStringLiteral("location"), curve.location}});
  }
  QString message;
  const QString state = this->state(monitor, message);
  const QString path = ScopePath::item(monitor.region.isEmpty() ? m_project->caseModel().setup.tree.regions.value(0).name : monitor.region,
                                       QStringLiteral("addons.") + monitor.addon, monitor.name);
  return {{QStringLiteral("name"), monitor.name},
          {QStringLiteral("addon"), monitor.addon},
          {QStringLiteral("label"), addon.value(QStringLiteral("label")).toString()},
          {QStringLiteral("group"), spec.value(QStringLiteral("group")).toString()},
          {QStringLiteral("about"), spec.value(QStringLiteral("about")).toString()},
          {QStringLiteral("explain"), filled(spec.value(QStringLiteral("explain")).toString(), monitor.params)},
          {QStringLiteral("output"), spec.value(QStringLiteral("output")).toString()},
          // The unit of what the graph shows, where its curves share one
          {QStringLiteral("unit"), units.size() == 1 ? units.first() : (units.isEmpty() ? curveUnit(monitor, {}) : QString())},
          {QStringLiteral("state"), state},
          {QStringLiteral("message"), message},
          {QStringLiteral("path"), path},
          {QStringLiteral("params"), monitor.params.toVariantMap()},
          {QStringLiteral("curves"), curves},
          {QStringLiteral("points"), points},
          {QStringLiteral("lastTime"), monitor.series.isEmpty() ? QVariant() : QVariant(monitor.series.lastTime())}};
}

QString MonitorView::curveColor(int index) const { return plotColor(index); }

const MonitorFiles::Series *MonitorView::series(const QString &name) const {
  const auto it = m_monitors.constFind(name);
  return it == m_monitors.cend() ? nullptr : &it->series;
}
