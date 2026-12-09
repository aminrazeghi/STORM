#include "CadView.h"

#include <QColor>

#include "CadModel.h"
#include "CadScene.h"
#include "Logger.h"
#include "ProjectManager.h"
#include "VtkViewport.h"
#include "cfdengine/FluidDomain.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QPointer>

#include <thread>

#ifdef STORM_HAS_FLUIDX
#include <Standard_Failure.hxx>
#endif

CadView::CadView(QObject *parent) : QObject(parent) {}

CadView::~CadView() = default;

bool CadView::keepsCad() const { return fluidDomainAvailable(); }

void CadView::setProject(ProjectManager *project) {
  m_project = project;
  connect(project, &ProjectManager::cadChanged, this, &CadView::refresh);
  connect(project, &ProjectManager::geometryChanged, this, &CadView::refresh);
  connect(project, &ProjectManager::projectOpened, this, [this] {
    m_shown.clear();
    m_hiddenBodies.clear();
    m_suppressed.clear();
    emit hiddenChanged();
    refresh();
  });
}

void CadView::setViewport(VtkViewport *viewport) {
  if (m_viewport == viewport)
    return;
  m_viewport = viewport;
  emit viewportChanged();
  refresh();
}

QVariantMap CadView::hidden() const {
  QVariantMap map;
  if (!m_project)
    return map;
  for (const QVariant &entry : m_project->cadItems()) {
    const QVariantMap item = entry.toMap();
    const QString id = item.value(QStringLiteral("id")).toString();
    if (!shown(id, !item.value(QStringLiteral("meshed")).toBool()))
      map.insert(id, true);
  }
  return map;
}

void CadView::setItemVisible(const QString &id, bool visible) {
  if (m_shown.contains(id) && m_shown.value(id) == visible)
    return;
  m_shown.insert(id, visible);
  emit hiddenChanged();
  pushScene();
}

void CadView::setBodyVisible(const QString &id, int index, bool visible) {
  const QString key = QStringLiteral("%1/%2").arg(id).arg(index);
  if (visible == !m_hiddenBodies.contains(key))
    return;
  if (visible)
    m_hiddenBodies.remove(key);
  else
    m_hiddenBodies.insert(key);
  emit hiddenChanged();
  pushScene();
}

QVariantMap CadView::hiddenBodies() const {
  QVariantMap map;
  for (const QString &key : m_hiddenBodies)
    map.insert(key, true);
  return map;
}

QVariantList CadView::components(const QString &id) const {
  QVariantList list;
#ifdef STORM_HAS_FLUIDX
  if (!m_project)
    return list;
  const CadItem *item = m_project->cadItem(id);
  if (!item)
    return list;
  const auto model = cached(QFileInfo(m_project->projectPath(item->file)).absoluteFilePath());
  if (!model || !model->model)
    return list;
  // CadModel's bodies are in the file's order, as these are
  const auto &bodies = model->model->bodies();
  for (size_t index = 0; index < bodies.size(); ++index) {
    const fluidx::Body &body = bodies[index];
    const vtkIdType triangles = index < model->bodies.size() && model->bodies[index].surface
                                    ? model->bodies[index].surface->GetNumberOfCells() : 0;
    list.append(QVariantMap{{QStringLiteral("index"), int(index)},
                            {QStringLiteral("name"), QString::fromStdString(body.name)},
                            {QStringLiteral("triangles"), qint64(triangles)}});
  }
#else
  Q_UNUSED(id)
#endif
  return list;
}

QVariantList CadView::bounds(const QString &id) const {
#ifdef STORM_HAS_FLUIDX
  if (!m_project)
    return {};
  const CadItem *item = m_project->cadItem(id);
  if (!item)
    return {};
  const auto model = cached(QFileInfo(m_project->projectPath(item->file)).absoluteFilePath());
  if (!model)
    return {};
  double low[3] = {1e300, 1e300, 1e300}, high[3] = {-1e300, -1e300, -1e300};
  for (const CadModel::Body &body : model->bodies) {
    if (!body.surface || body.surface->GetNumberOfPoints() == 0)
      continue;
    double b[6];
    body.surface->GetBounds(b);
    for (int k = 0; k < 3; ++k) {
      low[k] = std::min(low[k], b[2 * k]);
      high[k] = std::max(high[k], b[2 * k + 1]);
    }
  }
  if (low[0] > high[0])
    return {};
  // The CAD's millimetres
  return {low[0] / 1000, high[0] / 1000, low[1] / 1000, high[1] / 1000, low[2] / 1000, high[2] / 1000};
#else
  Q_UNUSED(id)
  return {};
#endif
}

std::shared_ptr<const CadModel> CadView::cached(const QString &path) const {
#ifdef STORM_HAS_FLUIDX
  const auto model = m_models.value(QFileInfo(path).absoluteFilePath());
  if (model && model->key == cadModelKey(path))
    return model;
#else
  Q_UNUSED(path)
#endif
  return nullptr;
}

void CadView::store(const std::shared_ptr<const CadModel> &model) {
#ifdef STORM_HAS_FLUIDX
  if (!model || !model->model)
    return;
  m_models.insert(QFileInfo(QString::fromStdString(model->model->path())).absoluteFilePath(), model);
  ++m_modelsRead;
  emit modelsReadChanged();
  pushScene();
#else
  Q_UNUSED(model)
#endif
}

void CadView::refresh() {
  if (!m_project)
    return;
  bool changed = false;
  for (const QVariant &entry : m_project->cadItems()) {
    const QVariantMap item = entry.toMap();
    // Suppressing or unsuppressing it hides or shows it, whatever the eye said before
    const QString id = item.value(QStringLiteral("id")).toString();
    const bool suppressed = !item.value(QStringLiteral("meshed")).toBool();
    if (m_suppressed.contains(id) && m_suppressed.value(id) != suppressed)
      changed = m_shown.remove(id) > 0 || changed;
    if (m_suppressed.value(id, !suppressed) != suppressed)
      changed = true;
    m_suppressed.insert(id, suppressed);
    const QString path = QFileInfo(item.value(QStringLiteral("file")).toString()).absoluteFilePath();
    if (item.value(QStringLiteral("exists")).toBool() && !cached(path) && !m_reading.contains(path))
      read(path);
  }
  if (changed)
    emit hiddenChanged();
  pushScene();
}

void CadView::read(const QString &path) {
#ifdef STORM_HAS_FLUIDX
  const QString key = cadModelKey(path);
  if (m_failed.contains(key))
    return;
  m_reading.insert(path);
  emit loadingChanged();
  QPointer<CadView> self(this);
  std::thread([self, path, key] {
    std::shared_ptr<CadModel> model;
    QString error;
    try {
      model = loadCadModel(path);
    } catch (const std::exception &failure) {
      error = QString::fromUtf8(failure.what());
    } catch (const Standard_Failure &failure) {
      error = QString::fromUtf8(failure.GetMessageString());
    }
    QMetaObject::invokeMethod(QCoreApplication::instance(), [self, path, key, model, error] {
      if (!self)
        return;
      self->m_reading.remove(path);
      emit self->loadingChanged();
      if (!model) {
        self->m_failed.insert(key);
        Logger::error(QCoreApplication::translate("CadView", "Cannot read %1: %2").arg(QFileInfo(path).fileName(), error));
        return;
      }
      // A file read again changed (its bodies edited): the bodies its eyes hid were by
      // index, which now names others
      if (self->m_models.contains(path) && self->m_project) {
        bool dropped = false;
        for (const QVariant &entry : self->m_project->cadItems()) {
          const QVariantMap item = entry.toMap();
          if (QFileInfo(item.value(QStringLiteral("file")).toString()).absoluteFilePath() != path)
            continue;
          const QString prefix = item.value(QStringLiteral("id")).toString() + QLatin1Char('/');
          for (auto it = self->m_hiddenBodies.begin(); it != self->m_hiddenBodies.end();) {
            if (it->startsWith(prefix)) {
              it = self->m_hiddenBodies.erase(it);
              dropped = true;
            } else {
              ++it;
            }
          }
        }
        if (dropped)
          emit self->hiddenChanged();
      }
      self->m_models.insert(path, model);
      ++self->m_modelsRead;
      emit self->modelsReadChanged();
      // A part just imported, or the project opened: the view goes to it
      self->pushScene(true);
    });
  }).detach();
#else
  Q_UNUSED(path)
#endif
}

void CadView::setColors(const QVariantMap &colors) {
  if (colors == m_colors)
    return;
  m_colors = colors;
  pushScene();
}

void CadView::pushScene(bool fit) {
  if (!m_viewport || !m_project)
    return;
  auto scene = std::make_shared<CadScene>();
  scene->fit = fit;
#ifdef STORM_HAS_FLUIDX
  for (const QVariant &entry : m_project->cadItems()) {
    const QVariantMap item = entry.toMap();
    const QString id = item.value(QStringLiteral("id")).toString();
    const bool meshed = item.value(QStringLiteral("meshed")).toBool();
    // Its STL shows it, once up to date
    if (!shown(id, !meshed) || item.value(QStringLiteral("converted")).toBool())
      continue;
    const auto model = cached(item.value(QStringLiteral("file")).toString());
    if (!model)
      continue;
    const bool fluid = item.value(QStringLiteral("kind")).toString() == QLatin1String("fluid");
    {
      // Its bodies as one shape: one draw call for the surface and one for the edges
      CadScene::Item shape;
      shape.key = QStringLiteral("cad:") + id;
      shape.surface = model->surface;
      shape.edges = model->edges;
      shape.color = fluid ? std::array<double, 3>{0.30, 0.58, 0.95} : std::array<double, 3>{0.74, 0.75, 0.79};
      if (const QColor tint(m_colors.value(id).toString()); tint.isValid())
        shape.color = {tint.redF(), tint.greenF(), tint.blueF()};
      // Suppressed, and shown by the eye: faint
      shape.opacity = meshed ? 1.0 : 0.18;
      shape.pickable = false;
      shape.styled = true;
      shape.object = id;
      for (size_t index = 0; index < model->bodies.size(); ++index) {
        shape.bodies.push_back(model->bodies[index].surface);
        shape.bodyHidden.push_back(m_hiddenBodies.contains(QStringLiteral("%1/%2").arg(id).arg(index)));
      }
      scene->items.push_back(shape);
    }
  }
#endif
  m_viewport->setCadScene(QStringLiteral("project"), scene);
}
