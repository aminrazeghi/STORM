#include "FluidDomainController.h"

#include "CadScene.h"
#include "CadView.h"
#include "Logger.h"
#include "ProjectManager.h"
#include "VtkViewport.h"
#include "cfdengine/FluidDomain.h"

#ifdef STORM_HAS_FLUIDX

#include "CadModel.h"

#include <fluidx/fluidx.hpp>
#include <fluidx/vtk.hpp>

#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtConcurrent/QtConcurrentRun>

#include <BRepBuilderAPI_Copy.hxx>
#include <Standard_Failure.hxx>

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <utility>

using namespace fluidx;

namespace {

// A background stage's outcome, applied on the GUI thread
struct Outcome {
  std::function<void()> commit;
  // After busy is cleared, such as the next stage
  std::function<void()> next;
  QString error;
  bool cancelled = false;
};

struct SettingRef {
  const char *key;
  double Settings::*d = nullptr;
  int Settings::*i = nullptr;
  bool Settings::*b = nullptr;
};

const SettingRef kSettings[] = {
    {"plug_depth", &Settings::plug_depth},
    {"plug_margin", &Settings::plug_margin},
    {"plug_extension", &Settings::plug_extension},
    {"samples", nullptr, &Settings::samples},
    {"min_radius", &Settings::min_radius},
    {"max_radius", &Settings::max_radius},
    {"ray_fraction", &Settings::ray_fraction},
    {"envelope_margin", &Settings::envelope_margin},
    {"fuzzy", &Settings::fuzzy},
    {"close_gaps", &Settings::close_gaps},
    {"min_region_volume", &Settings::min_region_volume},
    {"parallel", nullptr, nullptr, &Settings::parallel},
};

QVariantList toList(const Vec3 &v) { return {v[0], v[1], v[2]}; }

bool readVec(const QVariantMap &m, const char *key, Vec3 &out) {
  const QVariantList l = m.value(QLatin1String(key)).toList();
  if (l.size() != 3)
    return false;
  for (int i = 0; i < 3; ++i)
    out[size_t(i)] = l[i].toDouble();
  return true;
}

void normalize(Vec3 &v) {
  const double n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (n > 1e-12)
    for (double &c : v)
      c /= n;
}

// The keys present in m applied to p; false if that is not a usable plug
bool applyPlugMap(Plug &p, const QVariantMap &m) {
  if (m.contains(QStringLiteral("shape")))
    p.shape = plugShapeFromString(m.value(QStringLiteral("shape")).toString().toStdString());
  readVec(m, "base", p.base);
  if (readVec(m, "axis", p.axis))
    normalize(p.axis);
  if (readVec(m, "xdir", p.xdir))
    normalize(p.xdir);
  if (m.contains(QStringLiteral("radius")))
    p.radius = m.value(QStringLiteral("radius")).toDouble();
  if (m.contains(QStringLiteral("width")))
    p.width = m.value(QStringLiteral("width")).toDouble();
  if (m.contains(QStringLiteral("height")))
    p.height = m.value(QStringLiteral("height")).toDouble();
  if (m.contains(QStringLiteral("length")))
    p.length = m.value(QStringLiteral("length")).toDouble();
  const double n = std::sqrt(p.axis[0] * p.axis[0] + p.axis[1] * p.axis[1] + p.axis[2] * p.axis[2]);
  if (n < 1e-9 || !(p.length > 0))
    return false;
  if (p.isBox()) {
    if (p.width <= 0)
      p.width = 2 * p.radius;
    if (p.height <= 0)
      p.height = 2 * p.radius;
    if (p.width <= 0 || p.height <= 0)
      return false;
    p.radius = p.reach();
  } else {
    if (p.radius <= 0)
      p.radius = 0.5 * std::max(p.width, p.height);
    if (p.radius <= 0)
      return false;
  }
  return true;
}

Vec3 add(const Vec3 &a, const Vec3 &b, double t) { return {a[0] + t * b[0], a[1] + t * b[1], a[2] + t * b[2]}; }

// The CAD's millimetres to the view's metres
std::array<double, 3> metres(const Vec3 &v) { return {v[0] * 0.001, v[1] * 0.001, v[2] * 0.001}; }

} // namespace

struct FluidDomainController::State {
  Job job;
  std::shared_ptr<const CadModel> loaded;
  std::vector<Opening> detected;
  // Detected openings left open
  std::vector<int> disabled;
  std::optional<Result> result;
  std::vector<bool> bodyIncluded;

  std::shared_ptr<Progress> progress;
  mutable std::mutex progressMutex;
  double progressValue = 0;
  std::string progressStage;

  // Tessellations kept between scenes
  std::vector<vtkSmartPointer<vtkPolyData>> detectedPlugMeshes;
  std::vector<std::pair<int, vtkSmartPointer<vtkPolyData>>> regionMeshes;
  std::vector<vtkSmartPointer<vtkPolyData>> fillerMeshes;

  // A job of the project's fluid, applied once the part's openings are found, and the
  // regions it kept, for the extraction that follows
  std::optional<Job> restore;
  std::vector<int> pendingKeep;
  // The extraction under way is the project's fluid made again
  bool restoring = false;
  // The user plug as it was when a handle's drag began
  std::optional<Plug> dragStart;

  const Model *model() const { return loaded ? loaded->model.get() : nullptr; }

  std::vector<int> includedBodies() const {
    std::vector<int> out;
    if (const Model *m = model())
      for (const Body &b : m->bodies())
        if (bodyIncluded[size_t(b.index)] && b.closed)
          out.push_back(b.index);
    return out;
  }

  std::vector<Opening> activeOpenings() const {
    std::vector<Opening> out;
    for (const Opening &o : detected)
      if (std::find(disabled.begin(), disabled.end(), o.id) == disabled.end())
        out.push_back(o);
    int next = int(detected.size());
    for (const Plug &p : job.extra_plugs)
      out.push_back(openingFromPlug(p, next++));
    return out;
  }

  // The job as the project keeps it: bodies left out by name, openings left open, the
  // regions kept
  Job savedJob() const {
    Job saved = job;
    saved.exclude_bodies.clear();
    if (const Model *m = model())
      for (const Body &b : m->bodies())
        if (!bodyIncluded[size_t(b.index)])
          saved.exclude_bodies.push_back(b.name);
    saved.exclude_match = ExcludeMatch::Exact;
    saved.skip_openings = disabled;
    if (result && saved.keep == KeepMode::Ids)
      saved.keep_regions = result->kept;
    return saved;
  }
};

FluidDomainController::FluidDomainController(QObject *parent) : QObject(parent), d(std::make_unique<State>()) {
  // The bodies' opacity, until set, follows whether there are regions
  connect(this, &FluidDomainController::resultChanged, this, &FluidDomainController::viewChanged);
}

FluidDomainController::~FluidDomainController() {
  if (d->progress)
    d->progress->cancel();
}

bool FluidDomainController::available() const { return true; }

void FluidDomainController::setProject(ProjectManager *project) {
  m_project = project;
  // A fluid added, removed, or undone changes the part's list
  if (project)
    connect(project, &ProjectManager::cadChanged, this, &FluidDomainController::partFluidsChanged);
}

void FluidDomainController::setFluidName(const QString &name) {
  const QString trimmed = name.trimmed();
  if (trimmed == m_fluidName)
    return;
  m_fluidName = trimmed;
  // Another name is another fluid, not yet in the project as this one
  if (m_saved) {
    m_saved = false;
    emit resultChanged();
  }
  emit fluidNameChanged();
  emit partFluidsChanged();
}

QVariantList FluidDomainController::partFluids() const {
  QVariantList fluids;
  if (!m_project || m_part.isEmpty())
    return fluids;
  for (const CadItem &item : m_project->caseModel().cad) {
    if (item.isFluid() && item.source == m_part)
      fluids.append(QVariantMap{{QStringLiteral("id"), item.id}, {QStringLiteral("current"), item.id == m_fluidName}});
  }
  return fluids;
}

bool FluidDomainController::updatesFluid() const {
  const CadItem *item = m_project ? m_project->cadItem(m_fluidName) : nullptr;
  return item && item->isFluid() && item->source == m_part;
}

void FluidDomainController::newFluid() {
  if (!m_project || m_part.isEmpty())
    return;
  // <part>_fluid, then <part>_fluid2, ...: a name no item of the project has
  QString name = m_part + QStringLiteral("_fluid");
  for (int n = 2; m_project->cadItem(name); ++n)
    name = m_part + QStringLiteral("_fluid") + QString::number(n);
  setFluidName(name);
  setStatus(tr("A new fluid of %1: keep its regions, then add it.").arg(m_part));
}

void FluidDomainController::openFluid(const QString &fluid) {
  if (m_busy || m_part.isEmpty() || fluid == m_fluidName)
    return;
  const QString part = m_part;
  close();
  open(part, fluid);
}

double FluidDomainController::progress() const {
  std::lock_guard<std::mutex> lock(d->progressMutex);
  return d->progressValue;
}

QString FluidDomainController::stage() const {
  std::lock_guard<std::mutex> lock(d->progressMutex);
  // fluidx names its stages in lower case ("boolean", "finding openings")
  QString stage = QString::fromStdString(d->progressStage);
  if (!stage.isEmpty())
    stage[0] = stage[0].toUpper();
  return stage;
}

bool FluidDomainController::hasModel() const { return d->model() != nullptr; }
bool FluidDomainController::hasResult() const { return d->result.has_value(); }
double FluidDomainController::fluidVolume() const { return d->result ? d->result->fluid_volume : 0.0; }

QVariantList FluidDomainController::bodies() const {
  QVariantList out;
  if (const Model *m = d->model())
    for (const Body &b : m->bodies())
      out.append(QVariantMap{{QStringLiteral("index"), b.index},
                             {QStringLiteral("name"), QString::fromStdString(b.name)},
                             {QStringLiteral("closed"), b.closed},
                             {QStringLiteral("volume"), b.volume},
                             {QStringLiteral("faces"), b.faces},
                             {QStringLiteral("included"), bool(d->bodyIncluded[size_t(b.index)])}});
  return out;
}

QVariantList FluidDomainController::openings() const {
  QVariantList out;
  int userIndex = 0;
  const auto entry = [&](const Opening &o, bool enabled, bool user) {
    QVariantList regions;
    if (d->result)
      for (const Region &region : d->result->regions)
        if (std::find(region.ports.begin(), region.ports.end(), o.id) != region.ports.end())
          regions.append(region.id);
    const bool leaking = d->result && std::find(d->result->leaking_openings.begin(), d->result->leaking_openings.end(), o.id) !=
                                          d->result->leaking_openings.end();
    out.append(QVariantMap{{QStringLiteral("id"), o.id},
                           {QStringLiteral("body"), QString::fromStdString(o.body)},
                           {QStringLiteral("radius"), o.radius},
                           {QStringLiteral("boreLength"), o.bore_length},
                           {QStringLiteral("through"), o.through},
                           {QStringLiteral("escape"), o.ray_escape_fraction},
                           {QStringLiteral("center"), toList(o.end_center)},
                           {QStringLiteral("axis"), toList(o.axis)},
                           {QStringLiteral("enabled"), enabled},
                           {QStringLiteral("user"), user},
                           {QStringLiteral("userIndex"), user ? userIndex++ : -1},
                           {QStringLiteral("shape"), QString::fromLatin1(toString(o.plug.shape))},
                           {QStringLiteral("width"), o.plug.width},
                           {QStringLiteral("height"), o.plug.height},
                           {QStringLiteral("leaking"), leaking},
                           {QStringLiteral("regions"), regions}});
  };
  for (const Opening &o : d->detected)
    entry(o, std::find(d->disabled.begin(), d->disabled.end(), o.id) == d->disabled.end(), false);
  int next = int(d->detected.size());
  for (const Plug &p : d->job.extra_plugs)
    entry(openingFromPlug(p, next++), true, true);
  return out;
}

QVariantList FluidDomainController::userPlugs() const {
  QVariantList out;
  const int n = int(d->detected.size());
  for (size_t i = 0; i < d->job.extra_plugs.size(); ++i) {
    const Plug &p = d->job.extra_plugs[i];
    const auto xy = plugCrossAxes(p);
    out.append(QVariantMap{{QStringLiteral("index"), int(i)},
                           {QStringLiteral("opening"), n + int(i)},
                           {QStringLiteral("shape"), QString::fromLatin1(toString(p.shape))},
                           {QStringLiteral("base"), toList(p.base)},
                           {QStringLiteral("axis"), toList(p.axis)},
                           {QStringLiteral("xdir"), toList(xy[0])},
                           {QStringLiteral("radius"), p.radius},
                           {QStringLiteral("width"), p.width},
                           {QStringLiteral("height"), p.height},
                           {QStringLiteral("length"), p.length}});
  }
  return out;
}

QVariantList FluidDomainController::regions() const {
  QVariantList out;
  if (!d->result)
    return out;
  for (const Region &r : d->result->regions) {
    QVariantList ports;
    for (int p : r.ports)
      ports.append(p);
    out.append(QVariantMap{{QStringLiteral("id"), r.id},
                           {QStringLiteral("volume"), r.volume},
                           {QStringLiteral("area"), r.area},
                           {QStringLiteral("valid"), r.valid},
                           {QStringLiteral("ports"), ports},
                           {QStringLiteral("kept"), std::find(d->result->kept.begin(), d->result->kept.end(), r.id) != d->result->kept.end()}});
  }
  return out;
}

QStringList FluidDomainController::warnings() const {
  QStringList out;
  if (d->result)
    for (const std::string &w : d->result->warnings)
      out << QString::fromStdString(w);
  return out;
}

QStringList FluidDomainController::ports() const {
  QStringList out;
  if (!d->result)
    return out;
  for (const PortFace &port : d->result->port_faces) {
    const QString name = QStringLiteral("port_%1").arg(port.opening);
    if (std::find(d->result->kept.begin(), d->result->kept.end(), port.region) != d->result->kept.end() && !out.contains(name))
      out << name;
  }
  return out;
}

QVariantMap FluidDomainController::settings() const {
  QVariantMap m;
  const Settings &s = d->job.settings;
  for (const SettingRef &r : kSettings) {
    if (r.d)
      m.insert(QLatin1String(r.key), s.*(r.d));
    else if (r.i)
      m.insert(QLatin1String(r.key), s.*(r.i));
    else
      m.insert(QLatin1String(r.key), s.*(r.b));
  }
  return m;
}

void FluidDomainController::setSetting(const QString &key, const QVariant &value) {
  Settings &s = d->job.settings;
  for (const SettingRef &r : kSettings) {
    if (key != QLatin1String(r.key))
      continue;
    if (r.d)
      s.*(r.d) = value.toDouble();
    else if (r.i)
      s.*(r.i) = value.toInt();
    else
      s.*(r.b) = value.toBool();
    emit settingsChanged();
    return;
  }
}

QString FluidDomainController::keepMode() const { return QString::fromLatin1(toString(d->job.keep)); }

void FluidDomainController::setKeepMode(const QString &mode) {
  d->job.keep = keepModeFromString(mode.toStdString());
  if (d->result && d->job.keep != KeepMode::Ids) {
    keepRegions(*d->result, d->job.keep);
    markUnsaved();
    rebuildScene();
  }
  emit resultChanged();
  emit openingsChanged();
}

void FluidDomainController::setSelectedPlug(int index) {
  if (index < -1 || index >= int(d->job.extra_plugs.size()))
    index = -1;
  if (index == m_selectedPlug)
    return;
  m_selectedPlug = index;
  emit selectionChanged();
  rebuildScene();
}

void FluidDomainController::setHighlightedOpening(int id) {
  if (id == m_highlighted)
    return;
  m_highlighted = id;
  emit selectionChanged();
  rebuildScene();
}

void FluidDomainController::setPicking(bool picking) {
  if (picking == m_picking)
    return;
  m_picking = picking;
  if (picking)
    m_pickingFace = false;
  emit pickingChanged();
}

void FluidDomainController::setPickingFace(bool picking) {
  if (picking == m_pickingFace)
    return;
  m_pickingFace = picking;
  if (picking)
    m_picking = false;
  emit pickingChanged();
}

void FluidDomainController::setActive(bool active) {
  if (active == m_active)
    return;
  m_active = active;
  emit activeChanged();
  if (!active) {
    setPicking(false);
    setPickingFace(false);
  }
  if (m_viewport) {
    m_viewport->setCadLayerVisible(QStringLiteral("fluid"), active);
    m_viewport->setCadPicking(active ? QStringLiteral("fluid") : QString());
  }
}

void FluidDomainController::setViewport(VtkViewport *viewport) {
  if (m_viewport == viewport)
    return;
  for (const auto &connection : std::as_const(m_viewportConnections))
    disconnect(connection);
  m_viewportConnections.clear();
  m_viewport = viewport;
  if (viewport) {
    m_viewportConnections << connect(viewport, &VtkViewport::cadPicked, this,
                                     [this](const QString &layer, const QString &key, const QVector3D &point, const QVector3D &) {
                                       picked(layer, key, point);
                                     });
    m_viewportConnections << connect(viewport, &VtkViewport::cadHandleDragged, this, &FluidDomainController::handleDragged);
    m_viewportConnections << connect(viewport, &VtkViewport::cadHandleReleased, this, &FluidDomainController::handleReleased);
    viewport->setCadLayerVisible(QStringLiteral("fluid"), m_active);
    pushScene();
  }
  emit viewportChanged();
}

// ── Background stages ──

void FluidDomainController::setBusy(bool busy) {
  if (busy == m_busy)
    return;
  m_busy = busy;
  emit busyChanged();
}

void FluidDomainController::setStatus(const QString &status) {
  m_status = status;
  emit statusChanged();
}

void FluidDomainController::markUnsaved() {
  if (!m_saved)
    return;
  m_saved = false;
  emit resultChanged();
}

template <class F> void FluidDomainController::runAsync(const QString &what, F &&work) {
  if (m_busy)
    return;
  setBusy(true);
  setStatus(what + QStringLiteral("…"));
  {
    std::lock_guard<std::mutex> lock(d->progressMutex);
    d->progressValue = 0;
    d->progressStage = what.toStdString();
  }
  emit progressChanged();

  QPointer<FluidDomainController> self(this);
  auto lastEmit = std::make_shared<double>(-1.0);
  State *state = d.get();
  d->progress = std::make_shared<Progress>([self, state, lastEmit](double fraction, const std::string &stage) {
    {
      std::lock_guard<std::mutex> lock(state->progressMutex);
      state->progressValue = fraction;
      state->progressStage = stage;
    }
    if (std::abs(fraction - *lastEmit) < 0.01 && fraction < 1.0)
      return;
    *lastEmit = fraction;
    QMetaObject::invokeMethod(self.data(), [self] { if (self) emit self->progressChanged(); }, Qt::QueuedConnection);
  });

  auto progress = d->progress;
  auto *watcher = new QFutureWatcher<Outcome>(this);
  connect(watcher, &QFutureWatcher<Outcome>::finished, this, [this, watcher, what] {
    const Outcome outcome = watcher->result();
    watcher->deleteLater();
    if (outcome.cancelled) {
      setStatus(tr("%1: cancelled").arg(what));
    } else if (!outcome.error.isEmpty()) {
      setStatus(tr("%1 failed: %2").arg(what, outcome.error));
      Logger::error(tr("Fluid domain: %1 failed: %2").arg(what, outcome.error));
      emit errorOccurred(outcome.error);
    } else if (outcome.commit) {
      outcome.commit();
    }
    setBusy(false);
    if (outcome.next && outcome.error.isEmpty() && !outcome.cancelled)
      outcome.next();
  });
  watcher->setFuture(QtConcurrent::run([progress, work = std::forward<F>(work)]() -> Outcome {
    try {
      return work(*progress);
    } catch (const Cancelled &) {
      Outcome outcome;
      outcome.cancelled = true;
      return outcome;
    } catch (const std::exception &failure) {
      Outcome outcome;
      outcome.error = QString::fromUtf8(failure.what());
      return outcome;
    } catch (const Standard_Failure &failure) {
      Outcome outcome;
      outcome.error = QString::fromUtf8(failure.GetMessageString());
      return outcome;
    }
  }));
}

void FluidDomainController::cancel() {
  if (d->progress)
    d->progress->cancel();
}

void FluidDomainController::close() {
  cancel();
  d->loaded.reset();
  d->detected.clear();
  d->disabled.clear();
  d->result.reset();
  d->bodyIncluded.clear();
  d->detectedPlugMeshes.clear();
  d->regionMeshes.clear();
  d->fillerMeshes.clear();
  d->restore.reset();
  d->job = Job();
  m_part.clear();
  m_selectedPlug = -1;
  m_highlighted = -1;
  m_saved = false;
  setPicking(false);
  setStatus({});
  emit modelChanged();
  emit bodiesChanged();
  emit openingsChanged();
  emit resultChanged();
  emit settingsChanged();
  emit selectionChanged();
  rebuildScene();
}

void FluidDomainController::open(const QString &part, const QString &chosenFluid) {
  if (m_busy || !m_project)
    return;
  const CadItem *item = m_project->cadItem(part);
  if (!item || item->isFluid()) {
    if (part != m_part)
      close();
    return;
  }
  const QString path = m_project->projectPath(item->file);
  if (part == m_part && d->loaded && d->loaded->key == cadModelKey(path))
    return;
  close();
  m_part = part;
  // The project's fluid of this part, to open as it was made
  QString fluid = part + QStringLiteral("_fluid");
  for (const CadItem &other : m_project->caseModel().cad) {
    if (other.isFluid() && other.source == part && (chosenFluid.isEmpty() || other.id == chosenFluid)) {
      fluid = other.id;
      if (!other.job.isEmpty()) {
        try {
          d->restore = jobFromJson(QJsonDocument(other.job).toJson(QJsonDocument::Compact).toStdString());
        } catch (const std::exception &) {
        }
      }
      break;
    }
  }
  setFluidName(fluid);
  if (d->restore) {
    d->job.settings = d->restore->settings;
    emit settingsChanged();
  }
  emit modelChanged();

  const std::shared_ptr<const CadModel> cached = m_cadView ? m_cadView->cached(path) : nullptr;
  runAsync(tr("Loading %1").arg(part), [this, path, cached](const Progress &progress) {
    const std::shared_ptr<const CadModel> loaded = cached ? cached : std::shared_ptr<const CadModel>(loadCadModel(path, &progress));
    Outcome outcome;
    outcome.commit = [this, loaded, path] {
      d->loaded = loaded;
      if (m_cadView)
        m_cadView->store(loaded);
      d->job.cad = path.toStdString();
      const Model &model = *loaded->model;
      d->bodyIncluded.assign(model.bodies().size(), true);
      for (const Body &b : model.bodies()) {
        bool excluded = false;
        if (d->restore)
          excluded = std::find(d->restore->exclude_bodies.begin(), d->restore->exclude_bodies.end(), b.name) !=
                     d->restore->exclude_bodies.end();
        d->bodyIncluded[size_t(b.index)] = b.closed && !excluded;
      }
      int open = 0;
      for (const Body &b : model.bodies())
        open += b.closed ? 0 : 1;
      setStatus(open ? tr("%n bodies, %1 open and left out", "", int(model.bodies().size())).arg(open)
                     : tr("%n bodies", "", int(model.bodies().size())));
      emit modelChanged();
      emit bodiesChanged();
      rebuildScene(true);
    };
    outcome.next = [this] { detectOpenings(); };
    return outcome;
  });
}

void FluidDomainController::detectOpenings() {
  if (!d->loaded)
    return;
  const auto loaded = d->loaded;
  const Settings settings = d->job.settings;
  const std::vector<int> bodies = d->includedBodies();
  runAsync(tr("Finding openings"), [this, loaded, settings, bodies](const Progress &progress) {
    auto found = fluidx::detectOpenings(*loaded->model, bodies, settings, &progress);
    std::vector<vtkSmartPointer<vtkPolyData>> meshes;
    for (const Opening &opening : found)
      meshes.push_back(fluidx::vtk::plugSurface(opening.plug));
    Outcome outcome;
    outcome.commit = [this, found = std::move(found), meshes = std::move(meshes)]() mutable {
      d->detected = std::move(found);
      d->detectedPlugMeshes = std::move(meshes);
      d->disabled.clear();
      d->result.reset();
      d->regionMeshes.clear();
      d->fillerMeshes.clear();
      m_saved = false;
      // A fluid of the project brings back what it was made with
      if (d->restore) {
        for (int id : d->restore->skip_openings)
          if (id >= 0 && id < int(d->detected.size()))
            d->disabled.push_back(id);
        d->job.extra_plugs = d->restore->extra_plugs;
        d->job.keep = d->restore->keep;
        d->pendingKeep = d->restore->keep == KeepMode::Ids ? d->restore->keep_regions : std::vector<int>{};
      }
      int through = 0;
      for (const Opening &opening : d->detected)
        through += opening.through ? 1 : 0;
      setStatus(through ? tr("%n opening(s) found, %1 through-holes", "", int(d->detected.size())).arg(through)
                        : tr("%n opening(s) found", "", int(d->detected.size())));
      rebuildScene();
      emit openingsChanged();
      emit resultChanged();
    };
    outcome.next = [this] {
      // The project's fluid is extracted again, as it was, to show it; that result is
      // the project's already
      if (d->restore) {
        d->restore.reset();
        d->restoring = true;
        run();
      }
    };
    return outcome;
  });
}

void FluidDomainController::run() {
  if (!d->loaded)
    return;
  const auto loaded = d->loaded;
  Job job = d->job;
  job.exclude_bodies.clear();
  for (const Body &b : loaded->model->bodies())
    if (!d->bodyIncluded[size_t(b.index)])
      job.exclude_bodies.push_back(b.name);
  job.exclude_match = ExcludeMatch::Exact;
  // Region ids name those of an earlier result, except when the project's fluid is opened
  const std::vector<int> keepIds = std::exchange(d->pendingKeep, {});
  if (job.keep == KeepMode::Ids)
    job.keep = KeepMode::Largest;
  const auto openings = d->activeOpenings();
  const bool restoring = std::exchange(d->restoring, false);
  runAsync(tr("Extracting"), [this, loaded, job, openings, keepIds, restoring](const Progress &progress) {
    Result result = fluidx::extract(*loaded->model, job, openings, &progress);
    if (!keepIds.empty()) {
      std::vector<int> ids;
      for (int id : keepIds)
        if (id >= 0 && id < int(result.regions.size()))
          ids.push_back(id);
      if (!ids.empty())
        keepRegions(result, KeepMode::Ids, ids);
    }
    progress.report(0.0, "meshing regions");
    std::vector<std::pair<int, vtkSmartPointer<vtkPolyData>>> regions;
    for (const Region &region : result.regions) {
      progress.check();
      // Of a copy, as the bodies (CadModel): the result's shapes are left as fluidx made them
      regions.emplace_back(region.id, fluidx::vtk::surface(BRepBuilderAPI_Copy(region.shape, false, false).Shape(),
                                                           {cadDisplayDeflection(region.bbox), 0.35, true}));
    }
    std::vector<vtkSmartPointer<vtkPolyData>> fillers;
    for (const auto &filler : result.gap_fillers)
      fillers.push_back(fluidx::vtk::surface(BRepBuilderAPI_Copy(filler, false, false).Shape(), {0, 0.5, true}));
    Outcome outcome;
    const bool keptIds = !keepIds.empty();
    outcome.commit = [this, result = std::move(result), regions = std::move(regions), fillers = std::move(fillers), job,
                      keptIds, restoring]() mutable {
      d->result = std::move(result);
      d->job.keep = keptIds ? KeepMode::Ids : job.keep;
      d->regionMeshes = std::move(regions);
      d->fillerMeshes = std::move(fillers);
      m_saved = restoring;
      setStatus(d->result->kept.empty() ? tr("No sealed fluid region: see the warnings")
                                        : tr("Fluid volume %1 mm³, extracted in %2 s")
                                              .arg(d->result->fluid_volume, 0, 'f', 1)
                                              .arg(d->result->seconds, 0, 'f', 1));
      Logger::info(tr("Fluid domain of %1: %2").arg(m_part, m_status));
      for (const std::string &warning : d->result->warnings)
        Logger::warning(QString::fromStdString(warning));
      rebuildScene();
      emit resultChanged();
      emit openingsChanged();
    };
    return outcome;
  });
}

void FluidDomainController::addToProject() {
  if (!d->result || !m_project || !m_project->hasProject())
    return;
  static const QRegularExpression fileName(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_.-]*$"));
  if (!fileName.match(m_fluidName).hasMatch()) {
    emit errorOccurred(tr("\"%1\" cannot name the fluid: use letters, digits, _, -, and .").arg(m_fluidName));
    return;
  }
  if (m_fluidName == m_part) {
    emit errorOccurred(tr("Give the fluid a name other than the part's, %1.").arg(m_part));
    return;
  }
  // A name another part's fluid, or an STL, has would replace it
  if (const CadItem *other = m_project->cadItem(m_fluidName); other && (!other->isFluid() || other->source != m_part)) {
    emit errorOccurred(tr("%1 is the name of another item of the project: give this fluid its own.").arg(m_fluidName));
    return;
  }
  if (d->result->kept.empty()) {
    emit errorOccurred(tr("Keep at least one region as the fluid."));
    return;
  }
  auto directory = std::make_shared<QTemporaryDir>();
  if (!directory->isValid()) {
    emit errorOccurred(tr("Cannot create a temporary directory: %1").arg(directory->errorString()));
    return;
  }
  const auto result = std::make_shared<Result>(*d->result);
  const QString name = m_fluidName;
  const Job job = d->savedJob();
  runAsync(tr("Saving the fluid"), [this, directory, result, name, job](const Progress &) {
    SavedFluidDomain saved;
    QString error;
    if (!saveFluidDomain(*result, directory->path(), name, &saved, &error))
      throw Error(error.toStdString());
    Outcome outcome;
    outcome.commit = [this, directory, saved, name, job] {
      CadItem fluid;
      fluid.id = name;
      fluid.kind = QStringLiteral("fluid");
      fluid.source = m_part;
      fluid.ports = saved.ports;
      fluid.hasLocation = saved.hasLocation;
      fluid.location = saved.location;
      fluid.job = QJsonDocument::fromJson(QByteArray::fromStdString(jobToJson(job))).object();
      QString error;
      if (!m_project->addFluidDomain(fluid, directory->path(), &error)) {
        emit errorOccurred(error.isEmpty() ? tr("Cannot add the fluid to the project.") : error);
        return;
      }
      m_saved = true;
      setStatus(tr("%1 is in the project, with %n port(s); it is converted to STL for meshing", "", int(saved.ports.size())).arg(name));
      Logger::info(tr("Fluid domain %1 of %2 added to the project: %3 mm³, ports %4")
                       .arg(name, m_part)
                       .arg(d->result ? d->result->fluid_volume : 0.0, 0, 'f', 1)
                       .arg(saved.ports.isEmpty() ? tr("none") : saved.ports.join(QStringLiteral(", "))));
      emit resultChanged();
      emit added(name);
    };
    return outcome;
  });
}

// ── Edits ──

void FluidDomainController::openingsEdited() {
  rebuildScene();
  emit openingsChanged();
}

void FluidDomainController::setBodyIncluded(int index, bool included) {
  const Model *model = d->model();
  if (!model || index < 0 || index >= int(d->bodyIncluded.size()))
    return;
  if (!model->bodies()[size_t(index)].closed)
    included = false;
  if (d->bodyIncluded[size_t(index)] == included)
    return;
  d->bodyIncluded[size_t(index)] = included;
  rebuildScene();
  emit bodiesChanged();
}

void FluidDomainController::selectBodies(const QString &mode) {
  const Model *model = d->model();
  if (!model)
    return;
  for (const Body &b : model->bodies()) {
    const bool current = d->bodyIncluded[size_t(b.index)];
    const bool wanted = mode == QLatin1String("all") ? true : mode == QLatin1String("none") ? false : !current;
    d->bodyIncluded[size_t(b.index)] = wanted && b.closed;
  }
  rebuildScene();
  emit bodiesChanged();
}

void FluidDomainController::setOpeningEnabled(int id, bool enabled) {
  const int n = int(d->detected.size());
  if (id < 0)
    return;
  if (id >= n) {
    // A user plug: leaving it open removes it
    if (!enabled)
      removeUserPlug(id - n);
    return;
  }
  auto it = std::find(d->disabled.begin(), d->disabled.end(), id);
  if (enabled && it != d->disabled.end())
    d->disabled.erase(it);
  else if (!enabled && it == d->disabled.end())
    d->disabled.push_back(id);
  else
    return;
  openingsEdited();
}

void FluidDomainController::toggleOpening(int id) {
  if (id < 0 || id >= int(d->detected.size()))
    return;
  const bool enabled = std::find(d->disabled.begin(), d->disabled.end(), id) == d->disabled.end();
  setOpeningEnabled(id, !enabled);
}

void FluidDomainController::selectOpenings(const QString &mode) {
  std::vector<int> disabled;
  for (const Opening &o : d->detected) {
    const bool current = std::find(d->disabled.begin(), d->disabled.end(), o.id) == d->disabled.end();
    bool wanted = current;
    if (mode == QLatin1String("all"))
      wanted = true;
    else if (mode == QLatin1String("none"))
      wanted = false;
    else if (mode == QLatin1String("invert"))
      wanted = !current;
    else if (mode == QLatin1String("through"))
      wanted = current && !o.through;
    if (!wanted)
      disabled.push_back(o.id);
  }
  if (disabled == d->disabled)
    return;
  d->disabled = std::move(disabled);
  openingsEdited();
}

void FluidDomainController::setRegionKept(int id, bool kept) {
  if (!d->result || id < 0 || id >= int(d->result->regions.size()))
    return;
  std::vector<int> ids = d->result->kept;
  auto it = std::find(ids.begin(), ids.end(), id);
  if (kept && it == ids.end())
    ids.push_back(id);
  else if (!kept && it != ids.end())
    ids.erase(it);
  else
    return;
  std::sort(ids.begin(), ids.end());
  d->job.keep = KeepMode::Ids;
  keepRegions(*d->result, KeepMode::Ids, ids);
  m_saved = false;
  setStatus(tr("Fluid volume %1 mm³ in %n region(s)", "", int(ids.size())).arg(d->result->fluid_volume, 0, 'f', 1));
  rebuildScene();
  emit resultChanged();
}

void FluidDomainController::toggleRegion(int id) {
  if (!d->result)
    return;
  const bool kept = std::find(d->result->kept.begin(), d->result->kept.end(), id) != d->result->kept.end();
  setRegionKept(id, !kept);
}

void FluidDomainController::selectRegions(const QString &mode) {
  if (!d->result)
    return;
  std::vector<int> ids;
  for (const Region &r : d->result->regions) {
    const bool current = std::find(d->result->kept.begin(), d->result->kept.end(), r.id) != d->result->kept.end();
    const bool wanted = mode == QLatin1String("all") ? true : mode == QLatin1String("none") ? false : !current;
    if (wanted)
      ids.push_back(r.id);
  }
  d->job.keep = KeepMode::Ids;
  keepRegions(*d->result, KeepMode::Ids, ids);
  m_saved = false;
  setStatus(tr("Fluid volume %1 mm³ in %n region(s)", "", int(ids.size())).arg(d->result->fluid_volume, 0, 'f', 1));
  rebuildScene();
  emit resultChanged();
  emit openingsChanged();
}

void FluidDomainController::addPlug(const QString &shape) {
  const Model *model = d->model();
  if (!model)
    return;
  const BBox box = model->bbox();
  const double size = box.valid() ? box.diagonal() : 10.0;
  Plug plug;
  plug.base = box.valid() ? Vec3{0.5 * (box.min[0] + box.max[0]), 0.5 * (box.min[1] + box.max[1]), 0.5 * (box.min[2] + box.max[2])}
                          : Vec3{0, 0, 0};
  plug.axis = {0, 0, 1};
  plug.length = 0.1 * size;
  plug.shape = plugShapeFromString(shape.toStdString());
  if (plug.isBox()) {
    plug.width = 0.08 * size;
    plug.height = 0.04 * size;
    plug.radius = plug.reach();
  } else {
    plug.radius = 0.04 * size;
  }
  d->job.extra_plugs.push_back(plug);
  openingsEdited();
  setSelectedPlug(int(d->job.extra_plugs.size()) - 1);
}

void FluidDomainController::updateUserPlug(int index, const QVariantMap &changes) {
  if (index < 0 || index >= int(d->job.extra_plugs.size()))
    return;
  Plug plug = d->job.extra_plugs[size_t(index)];
  if (!applyPlugMap(plug, changes)) {
    emit errorOccurred(tr("That would make an empty plug."));
    emit openingsChanged();
    return;
  }
  d->job.extra_plugs[size_t(index)] = plug;
  openingsEdited();
}

void FluidDomainController::removeUserPlug(int index) {
  if (index < 0 || index >= int(d->job.extra_plugs.size()))
    return;
  d->job.extra_plugs.erase(d->job.extra_plugs.begin() + index);
  if (m_selectedPlug >= int(d->job.extra_plugs.size()) || m_selectedPlug == index) {
    m_selectedPlug = -1;
    emit selectionChanged();
  }
  openingsEdited();
}

void FluidDomainController::removeUserPlugs() {
  if (d->job.extra_plugs.empty())
    return;
  d->job.extra_plugs.clear();
  m_selectedPlug = -1;
  emit selectionChanged();
  openingsEdited();
}

void FluidDomainController::plugAt(double x, double y, double z, int body) {
  if (!d->loaded)
    return;
  const auto loaded = d->loaded;
  const Settings settings = d->job.settings;
  const std::vector<int> bodies = d->includedBodies();
  const Vec3 point{x, y, z};
  runAsync(tr("Fitting a plug"), [this, loaded, settings, bodies, point, body](const Progress &) {
    const Plug plug = plugAtPoint(*loaded->model, bodies, point, settings, body);
    Outcome outcome;
    outcome.commit = [this, plug] {
      d->job.extra_plugs.push_back(plug);
      setStatus(plug.isBox() ? tr("Box plug added, %1 × %2 mm").arg(plug.width, 0, 'f', 2).arg(plug.height, 0, 'f', 2)
                             : tr("Round plug added, radius %1 mm").arg(plug.radius, 0, 'f', 2));
      setPicking(false);
      openingsEdited();
      setSelectedPlug(int(d->job.extra_plugs.size()) - 1);
    };
    return outcome;
  });
}

void FluidDomainController::plugFaceAt(double x, double y, double z, int body) {
  if (!d->loaded)
    return;
  const auto loaded = d->loaded;
  const Settings settings = d->job.settings;
  const std::vector<int> bodies = d->includedBodies();
  const Vec3 point{x, y, z};
  runAsync(tr("Finding the openings of a face"), [this, loaded, settings, bodies, point, body](const Progress &) {
    const std::vector<Plug> plugs = plugsOnFace(*loaded->model, bodies, point, settings, body);
    Outcome outcome;
    outcome.commit = [this, plugs] {
      // An opening plugged already (picked before, or this face picked twice) keeps its plug
      int added = 0;
      for (const Plug &plug : plugs) {
        const bool known = std::any_of(d->job.extra_plugs.begin(), d->job.extra_plugs.end(), [&](const Plug &other) {
          const double gap = std::hypot(std::hypot(plug.base[0] - other.base[0], plug.base[1] - other.base[1]), plug.base[2] - other.base[2]);
          return gap < 0.25 * std::max(1e-6, std::min(plug.reach(), other.reach()));
        });
        if (known)
          continue;
        d->job.extra_plugs.push_back(plug);
        ++added;
      }
      const int round = int(std::count_if(plugs.begin(), plugs.end(), [](const Plug &plug) { return !plug.isBox(); }));
      const int skipped = int(plugs.size()) - added;
      setStatus(tr("%n opening(s) found in the face", "", int(plugs.size()))
                + (round > 0 && round < int(plugs.size()) ? tr(" (%1 round, %2 not)").arg(round).arg(int(plugs.size()) - round)
                                                          : round > 0 ? tr(", round") : QString())
                + (skipped > 0 ? tr("; %n already plugged", "", skipped) : QString()) + QLatin1Char('.'));
      setPickingFace(false);
      openingsEdited();
      setSelectedPlug(-1);
    };
    return outcome;
  });
}

// ── The view ──

void FluidDomainController::picked(const QString &layer, const QString &key, const QVector3D &point) {
  if (layer != QLatin1String("fluid") || m_busy)
    return;
  const QString kind = key.section(QLatin1Char(':'), 0, 0);
  const int index = key.section(QLatin1Char(':'), 1).toInt();
  if (m_picking || m_pickingFace) {
    // Around an opening, on its body's face; or anywhere on the face with the openings
    if (kind == QLatin1String("body")) {
      if (m_pickingFace)
        plugFaceAt(point.x() * 1000.0, point.y() * 1000.0, point.z() * 1000.0, index);
      else
        plugAt(point.x() * 1000.0, point.y() * 1000.0, point.z() * 1000.0, index);
    }
    return;
  }
  if (kind == QLatin1String("plug")) {
    toggleOpening(index);
    setHighlightedOpening(index);
  } else if (kind == QLatin1String("userplug")) {
    setSelectedPlug(index);
  } else if (kind == QLatin1String("region")) {
    toggleRegion(index);
  } else {
    setSelectedPlug(-1);
  }
}

void FluidDomainController::handleDragged(const QString &layer, int handle, double distance) {
  if (layer != QLatin1String("fluid") || !m_active || m_selectedPlug < 0 || m_selectedPlug >= int(d->job.extra_plugs.size()))
    return;
  if (!d->dragStart)
    d->dragStart = d->job.extra_plugs[size_t(m_selectedPlug)];
  Plug plug = *d->dragStart;
  const double t = distance * 1000.0;
  const auto xy = plugCrossAxes(plug);
  const double least = 1e-3 * std::max(1.0, plug.reach());
  switch (handle) {
  case 0:
    plug.base = add(plug.base, xy[0], t);
    break;
  case 1:
    plug.base = add(plug.base, xy[1], t);
    break;
  case 2:
    plug.base = add(plug.base, plug.axis, -t);
    break;
  case 3:
    plug.length = std::max(least, plug.length + t);
    break;
  case 4:
    if (plug.isBox())
      plug.width = std::max(least, plug.width + 2 * t);
    else
      plug.radius = std::max(least, plug.radius + t);
    break;
  case 5:
    plug.height = std::max(least, plug.height + 2 * t);
    break;
  default:
    return;
  }
  if (plug.isBox())
    plug.radius = plug.reach();
  d->job.extra_plugs[size_t(m_selectedPlug)] = plug;
  openingsEdited();
}

void FluidDomainController::handleReleased() { d->dragStart.reset(); }

void FluidDomainController::rebuildScene(bool fit) {
  auto scene = std::make_shared<CadScene>();
  scene->fit = fit;
  const bool results = d->result.has_value() && !d->regionMeshes.empty();
  if (d->loaded && m_showBodies) {
    for (size_t i = 0; i < d->loaded->bodies.size(); ++i) {
      const bool included = i < d->bodyIncluded.size() && d->bodyIncluded[i];
      if (!included && !m_showExcluded)
        continue;
      CadScene::Item body;
      body.key = QStringLiteral("body:%1").arg(i);
      body.surface = d->loaded->bodies[i].surface;
      body.edges = m_showEdges ? d->loaded->bodies[i].edges : nullptr;
      body.color = {0.74, 0.75, 0.79};
      // See-through, so plugs in the bores and the fluid show; one left out fainter still
      body.opacity = included ? bodyOpacity() : std::min(0.06, bodyOpacity());
      body.pickable = included;
      body.styled = true;
      scene->items.push_back(body);
    }
  }
  for (const Opening &o : d->detected) {
    if (!m_showPlugs)
      break;
    const bool enabled = std::find(d->disabled.begin(), d->disabled.end(), o.id) == d->disabled.end();
    const bool leaking = d->result && std::find(d->result->leaking_openings.begin(), d->result->leaking_openings.end(), o.id) !=
                                          d->result->leaking_openings.end();
    CadScene::Item plug;
    plug.key = QStringLiteral("plug:%1").arg(o.id);
    plug.surface = o.id < int(d->detectedPlugMeshes.size()) ? d->detectedPlugMeshes[size_t(o.id)] : fluidx::vtk::plugSurface(o.plug);
    if (o.id == m_highlighted)
      plug.color = {0.20, 0.90, 0.95};
    else if (leaking)
      plug.color = {0.90, 0.25, 0.25};
    else if (enabled)
      plug.color = {1.0, 0.55, 0.10};
    else
      plug.color = {0.55, 0.55, 0.58};
    plug.opacity = enabled || o.id == m_highlighted ? 0.95 : 0.3;
    scene->items.push_back(plug);
  }
  for (size_t i = 0; i < d->job.extra_plugs.size() && m_showPlugs; ++i) {
    const Plug &p = d->job.extra_plugs[i];
    CadScene::Item plug;
    plug.key = QStringLiteral("userplug:%1").arg(i);
    plug.surface = fluidx::vtk::plugSurface(p);
    plug.color = int(i) == m_selectedPlug ? std::array<double, 3>{0.98, 0.85, 0.20} : std::array<double, 3>{0.85, 0.25, 0.85};
    plug.opacity = 0.9;
    scene->items.push_back(plug);
  }
  if (d->result) {
    for (const auto &[id, mesh] : d->regionMeshes) {
      const bool kept = std::find(d->result->kept.begin(), d->result->kept.end(), id) != d->result->kept.end();
      if (kept ? !m_showFluid : !m_showOtherRegions)
        continue;
      CadScene::Item region;
      region.key = QStringLiteral("region:%1").arg(id);
      region.surface = mesh;
      region.color = kept ? std::array<double, 3>{0.25, 0.55, 0.95} : std::array<double, 3>{0.30, 0.78, 0.40};
      region.opacity = kept ? 0.85 : 0.35;
      scene->items.push_back(region);
    }
    for (const auto &mesh : d->fillerMeshes) {
      if (!m_showFillers)
        break;
      CadScene::Item filler;
      filler.key = QStringLiteral("filler");
      filler.surface = mesh;
      filler.color = {0.90, 0.30, 0.30};
      filler.opacity = 0.6;
      filler.pickable = false;
      scene->items.push_back(filler);
    }
  }
  // The selected plug's handles: across the face (x, y), along the axis, its length, and
  // its size
  if (m_showPlugs && m_selectedPlug >= 0 && m_selectedPlug < int(d->job.extra_plugs.size())) {
    const Plug &p = d->job.extra_plugs[size_t(m_selectedPlug)];
    const auto xy = plugCrossAxes(p);
    const Vec3 middle = add(p.base, p.axis, 0.5 * p.length);
    const Vec3 tip = add(p.base, p.axis, p.length);
    const Vec3 back{-p.axis[0], -p.axis[1], -p.axis[2]};
    const auto handle = [&](const Vec3 &origin, const Vec3 &direction, const QString &role) {
      scene->handles.push_back({metres(origin), {direction[0], direction[1], direction[2]}, role});
    };
    handle(middle, xy[0], QStringLiteral("move"));
    handle(middle, xy[1], QStringLiteral("move"));
    handle(middle, back, QStringLiteral("move"));
    handle(tip, p.axis, QStringLiteral("length"));
    handle(add(p.base, xy[0], p.isBox() ? 0.5 * p.width : p.radius), xy[0], QStringLiteral("size"));
    if (p.isBox())
      handle(add(p.base, xy[1], 0.5 * p.height), xy[1], QStringLiteral("size"));
  }
  m_scene = scene;
  pushScene();
  const bool empty = d->loaded && scene->items.empty();
  if (empty != m_sceneEmpty) {
    m_sceneEmpty = empty;
    emit viewChanged();
  }
}

void FluidDomainController::pushScene() {
  if (m_viewport)
    m_viewport->setCadScene(QStringLiteral("fluid"), m_scene);
}

#else // !STORM_HAS_FLUIDX

struct FluidDomainController::State {};

FluidDomainController::FluidDomainController(QObject *parent) : QObject(parent), d(std::make_unique<State>()) {}
FluidDomainController::~FluidDomainController() = default;
bool FluidDomainController::available() const { return false; }
void FluidDomainController::setProject(ProjectManager *project) { m_project = project; }
void FluidDomainController::setFluidName(const QString &) {}
double FluidDomainController::progress() const { return 0; }
QString FluidDomainController::stage() const { return {}; }
bool FluidDomainController::hasModel() const { return false; }
bool FluidDomainController::hasResult() const { return false; }
QVariantList FluidDomainController::bodies() const { return {}; }
QVariantList FluidDomainController::openings() const { return {}; }
QVariantList FluidDomainController::userPlugs() const { return {}; }
QVariantList FluidDomainController::regions() const { return {}; }
QStringList FluidDomainController::warnings() const { return {}; }
double FluidDomainController::fluidVolume() const { return 0; }
QStringList FluidDomainController::ports() const { return {}; }
QVariantMap FluidDomainController::settings() const { return {}; }
QString FluidDomainController::keepMode() const { return {}; }
void FluidDomainController::setKeepMode(const QString &) {}
void FluidDomainController::setSelectedPlug(int) {}
void FluidDomainController::setHighlightedOpening(int) {}
void FluidDomainController::setPicking(bool) {}
void FluidDomainController::setActive(bool active) { m_active = active; }
void FluidDomainController::setViewport(VtkViewport *viewport) { m_viewport = viewport; }
void FluidDomainController::open(const QString &, const QString &) {}
void FluidDomainController::newFluid() {}
void FluidDomainController::openFluid(const QString &) {}
QVariantList FluidDomainController::partFluids() const { return {}; }
bool FluidDomainController::updatesFluid() const { return false; }
void FluidDomainController::close() {}
void FluidDomainController::detectOpenings() {}
void FluidDomainController::run() {}
void FluidDomainController::cancel() {}
void FluidDomainController::addToProject() {}
void FluidDomainController::setBodyIncluded(int, bool) {}
void FluidDomainController::setOpeningEnabled(int, bool) {}
void FluidDomainController::toggleOpening(int) {}
void FluidDomainController::setRegionKept(int, bool) {}
void FluidDomainController::toggleRegion(int) {}
void FluidDomainController::setSetting(const QString &, const QVariant &) {}
void FluidDomainController::selectBodies(const QString &) {}
void FluidDomainController::selectOpenings(const QString &) {}
void FluidDomainController::selectRegions(const QString &) {}
void FluidDomainController::addPlug(const QString &) {}
void FluidDomainController::updateUserPlug(int, const QVariantMap &) {}
void FluidDomainController::removeUserPlug(int) {}
void FluidDomainController::removeUserPlugs() {}
void FluidDomainController::picked(const QString &, const QString &, const QVector3D &) {}
void FluidDomainController::handleDragged(const QString &, int, double) {}
void FluidDomainController::handleReleased() {}
void FluidDomainController::plugAt(double, double, double, int) {}
void FluidDomainController::rebuildScene(bool) {}
void FluidDomainController::pushScene() {}
void FluidDomainController::openingsEdited() {}
void FluidDomainController::setBusy(bool) {}
void FluidDomainController::setStatus(const QString &) {}
void FluidDomainController::markUnsaved() {}

#endif // STORM_HAS_FLUIDX

// ── The view's options (any build) ──

double FluidDomainController::bodyOpacity() const {
  if (m_bodyOpacity > 0)
    return m_bodyOpacity;
  // Fainter once there are regions, which are inside the bodies
  return hasResult() ? 0.12 : 0.35;
}

QVariantMap FluidDomainController::view() const {
  return {{QStringLiteral("bodies"), m_showBodies},       {QStringLiteral("bodyOpacity"), bodyOpacity()},
          {QStringLiteral("edges"), m_showEdges},         {QStringLiteral("excluded"), m_showExcluded},
          {QStringLiteral("plugs"), m_showPlugs},         {QStringLiteral("fluid"), m_showFluid},
          {QStringLiteral("otherRegions"), m_showOtherRegions}, {QStringLiteral("fillers"), m_showFillers},
          {QStringLiteral("empty"), m_sceneEmpty}};
}

void FluidDomainController::setViewOption(const QString &key, const QVariant &value) {
  if (key == QLatin1String("bodyOpacity")) {
    m_bodyOpacity = std::clamp(value.toDouble(), 0.05, 1.0);
  } else {
    const std::pair<const char *, bool *> flags[] = {
        {"bodies", &m_showBodies}, {"edges", &m_showEdges},   {"excluded", &m_showExcluded},  {"plugs", &m_showPlugs},
        {"fluid", &m_showFluid},   {"otherRegions", &m_showOtherRegions}, {"fillers", &m_showFillers}};
    bool *flag = nullptr;
    for (const auto &[name, target] : flags) {
      if (key == QLatin1String(name))
        flag = target;
    }
    if (!flag || *flag == value.toBool())
      return;
    *flag = value.toBool();
  }
  emit viewChanged();
  rebuildScene();
}
