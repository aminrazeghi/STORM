#include "SplitPlaneController.h"

#include "CadScene.h"
#include "VtkViewport.h"

#include <vtkCellArray.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>

#include <cmath>

namespace {

const QString kLayer = QStringLiteral("split");
const double kPi = 3.14159265358979323846;

double dot(const std::array<double, 3> &a, const std::array<double, 3> &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
std::array<double, 3> cross(const std::array<double, 3> &a, const std::array<double, 3> &b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
std::array<double, 3> unit(const std::array<double, 3> &a) {
  const double length = std::sqrt(dot(a, a));
  return length > 0 ? std::array<double, 3>{a[0] / length, a[1] / length, a[2] / length} : a;
}
// Components a rounding error from zero are zero, so an axis stays exact
std::array<double, 3> tidy(std::array<double, 3> a) {
  for (double &c : a)
    c = std::abs(c) < 1e-12 ? 0 : c;
  return unit(a);
}
QVariantList list(const std::array<double, 3> &a) { return {a[0], a[1], a[2]}; }

} // namespace

SplitPlaneController::SplitPlaneController(QObject *parent) : QObject(parent) {}

QVariantList SplitPlaneController::origin() const { return list(m_origin); }
QVariantList SplitPlaneController::normal() const { return list(m_normal); }

void SplitPlaneController::setViewport(VtkViewport *viewport) {
  if (m_viewport == viewport)
    return;
  for (const auto &connection : m_connections)
    disconnect(connection);
  m_connections.clear();
  m_viewport = viewport;
  if (viewport) {
    m_connections << connect(viewport, &VtkViewport::cadHandleDragged, this, &SplitPlaneController::handleDragged);
    m_connections << connect(viewport, &VtkViewport::cadHandleReleased, this, &SplitPlaneController::handleReleased);
  }
  emit viewportChanged();
  pushScene();
}

void SplitPlaneController::setActive(bool active) {
  if (active == m_active)
    return;
  m_active = active;
  m_dragStart.reset();
  emit activeChanged();
  pushScene();
}

void SplitPlaneController::setTarget(const QString &id, const QString &kind, const QVariantList &bounds) {
  const bool same = id == m_target && kind == m_kind;
  m_target = id;
  m_kind = kind;
  if (bounds.size() == 6) {
    for (int i = 0; i < 6; ++i)
      m_bounds[size_t(i)] = bounds[i].toDouble();
  }
  // A round step about a two-hundredth of its size
  const double size = std::sqrt(std::pow(m_bounds[1] - m_bounds[0], 2) + std::pow(m_bounds[3] - m_bounds[2], 2) +
                                std::pow(m_bounds[5] - m_bounds[4], 2));
  m_step = size > 0 ? std::pow(10.0, std::floor(std::log10(size / 100))) : 0.001;
  emit targetChanged();
  if (!same)
    centre();
  else
    pushScene();
}

void SplitPlaneController::setOrigin(int axis, double value) {
  if (axis < 0 || axis > 2 || !std::isfinite(value))
    return;
  m_origin[size_t(axis)] = value;
  changed();
}

void SplitPlaneController::setNormal(const QVariantList &normal) {
  if (normal.size() != 3)
    return;
  const Vec n{normal[0].toDouble(), normal[1].toDouble(), normal[2].toDouble()};
  if (!(dot(n, n) > 0) || !std::isfinite(dot(n, n)))
    return;
  m_normal = tidy(n);
  changed();
}

void SplitPlaneController::setNormalComponent(int axis, double value) {
  if (axis < 0 || axis > 2)
    return;
  Vec n = m_normal;
  n[size_t(axis)] = value;
  setNormal(list(n));
}

void SplitPlaneController::alignNormal(int axis) {
  if (axis < 0 || axis > 2)
    return;
  Vec n{0, 0, 0};
  n[size_t(axis)] = m_normal[size_t(axis)] < 0 ? -1 : 1;
  m_normal = n;
  changed();
}

void SplitPlaneController::flip() {
  m_normal = {-m_normal[0], -m_normal[1], -m_normal[2]};
  m_normal = tidy(m_normal);
  changed();
}

void SplitPlaneController::centre() {
  m_origin = {(m_bounds[0] + m_bounds[1]) / 2, (m_bounds[2] + m_bounds[3]) / 2, (m_bounds[4] + m_bounds[5]) / 2};
  changed();
}

void SplitPlaneController::rotate(int axis, double degrees) {
  if (axis < 0 || axis > 2 || !std::isfinite(degrees))
    return;
  const double a = degrees * kPi / 180;
  const double c = std::cos(a), s = std::sin(a);
  const int i = (axis + 1) % 3, j = (axis + 2) % 3;
  Vec n = m_normal;
  n[size_t(i)] = c * m_normal[size_t(i)] - s * m_normal[size_t(j)];
  n[size_t(j)] = s * m_normal[size_t(i)] + c * m_normal[size_t(j)];
  m_normal = tidy(n);
  changed();
}

void SplitPlaneController::changed() {
  emit planeChanged();
  pushScene();
}

std::array<SplitPlaneController::Vec, 2> SplitPlaneController::axes(const Vec &n) const {
  // Along the world axis least like the normal, so an axis-aligned plane's arrows are too
  int least = 0;
  for (int k = 1; k < 3; ++k) {
    if (std::abs(n[size_t(k)]) < std::abs(n[size_t(least)]))
      least = k;
  }
  Vec helper{0, 0, 0};
  helper[size_t(least)] = 1;
  const Vec v = unit(cross(n, helper));
  const Vec u = cross(v, n);
  return {u, v};
}

double SplitPlaneController::radius() const {
  const double size = std::sqrt(std::pow(m_bounds[1] - m_bounds[0], 2) + std::pow(m_bounds[3] - m_bounds[2], 2) +
                                std::pow(m_bounds[5] - m_bounds[4], 2));
  return size > 0 ? 0.45 * size : 0.5;
}

void SplitPlaneController::handleDragged(const QString &layer, int handle, double distance) {
  if (layer != kLayer || !m_active)
    return;
  if (!m_dragStart) {
    const auto [u, v] = axes(m_normal);
    m_dragStart = Start{m_origin, m_normal, u, v};
  }
  const Start &start = *m_dragStart;
  const double moved = std::round(distance / m_step) * m_step;
  const auto along = [&](const Vec &direction) {
    m_origin = {start.origin[0] + moved * direction[0], start.origin[1] + moved * direction[1],
                start.origin[2] + moved * direction[2]};
  };
  const auto tilt = [&](const Vec &towards) {
    // The arrow's foot, at the plane's edge along towards, follows the pointer along the
    // normal: the plane turns about the axis at right angles to both, by whole degrees
    const double degrees = std::round(std::atan2(distance, radius()) * 180 / kPi);
    const double a = degrees * kPi / 180;
    m_normal = tidy({start.normal[0] * std::cos(a) - towards[0] * std::sin(a),
                     start.normal[1] * std::cos(a) - towards[1] * std::sin(a),
                     start.normal[2] * std::cos(a) - towards[2] * std::sin(a)});
  };
  switch (handle) {
  case 0: along(start.normal); break;
  case 1: along(start.u); break;
  case 2: along(start.v); break;
  case 3: tilt(start.u); break;
  case 4: tilt(start.v); break;
  default: return;
  }
  changed();
}

void SplitPlaneController::handleReleased() { m_dragStart.reset(); }

void SplitPlaneController::pushScene() {
  if (!m_viewport)
    return;
  if (!m_active || m_target.isEmpty()) {
    m_viewport->setCadScene(kLayer, nullptr);
    return;
  }
  auto scene = std::make_shared<CadScene>();
  scene->scale = 1;
  // While dragging, the plane's axes follow the ones at the press, turned into the plane
  // as it tilts, so the arrows do not jump
  const Vec n = m_normal;
  Vec u, v;
  if (m_dragStart) {
    const Vec &from = m_dragStart->u;
    const double along = dot(from, n);
    u = unit({from[0] - along * n[0], from[1] - along * n[1], from[2] - along * n[2]});
    v = cross(n, u);
  } else {
    const auto both = axes(n);
    u = both[0];
    v = both[1];
  }
  const double r = radius();
  const auto at = [&](double a, double b) {
    return Vec{m_origin[0] + a * u[0] + b * v[0], m_origin[1] + a * u[1] + b * v[1], m_origin[2] + a * u[2] + b * v[2]};
  };
  auto points = vtkSmartPointer<vtkPoints>::New();
  for (const auto &[a, b] : {std::pair{-r, -r}, std::pair{r, -r}, std::pair{r, r}, std::pair{-r, r}}) {
    const Vec p = at(a, b);
    points->InsertNextPoint(p[0], p[1], p[2]);
  }
  auto quad = vtkSmartPointer<vtkCellArray>::New();
  const vtkIdType corners[4] = {0, 1, 2, 3};
  quad->InsertNextCell(4, corners);
  auto surface = vtkSmartPointer<vtkPolyData>::New();
  surface->SetPoints(points);
  surface->SetPolys(quad);
  auto outline = vtkSmartPointer<vtkCellArray>::New();
  const vtkIdType loop[5] = {0, 1, 2, 3, 0};
  outline->InsertNextCell(5, loop);
  auto edges = vtkSmartPointer<vtkPolyData>::New();
  edges->SetPoints(points);
  edges->SetLines(outline);

  CadScene::Item plane;
  plane.key = QStringLiteral("plane");
  plane.surface = surface;
  plane.edges = edges;
  plane.color = {1.0, 0.62, 0.2};
  plane.opacity = 0.3;
  plane.pickable = false;
  scene->items.push_back(plane);

  const auto handle = [&](const Vec &origin, const Vec &direction, const QString &role) {
    scene->handles.push_back(CadScene::Handle{origin, direction, role});
  };
  // The moving arrows at a corner of the plane, outside the target, which would hide them
  const Vec corner = at(-r, r);
  handle(corner, n, QStringLiteral("length"));
  handle(corner, u, QStringLiteral("move"));
  handle(corner, v, QStringLiteral("move"));
  handle(at(r, 0), n, QStringLiteral("rotate"));
  handle(at(0, r), n, QStringLiteral("rotate"));
  m_viewport->setCadScene(kLayer, scene);
}
