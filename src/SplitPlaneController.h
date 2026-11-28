#ifndef SPLITPLANECONTROLLER_H
#define SPLITPLANECONTROLLER_H

#include <QObject>
#include <QPointer>
#include <QVariantList>

#include <array>
#include <optional>

class VtkViewport;

/**
 * Geometry's Split by Plane section, as the QML singleton SplitPlane: the plane a symmetric
 * STL or CAD item is cut by (MeshWorkflow::splitGeometry), shown in the view as the CAD
 * layer "split" while the section shows, with arrows to drag: the blue one moves it along
 * its normal and points to the side kept, the light blue ones across (all three at a
 * corner of the plane, clear of the target), and the orange ones at its edges tilt it.
 * Moves land on a round step (about a hundredth of the target's size), turns on whole
 * degrees. Everything is in metres; the plane lasts for the session.
 */
class SplitPlaneController : public QObject {
  Q_OBJECT
  Q_MOC_INCLUDE("VtkViewport.h")
  // The STL or CAD item cut, and which ("stl" or "cad")
  Q_PROPERTY(QString target READ target NOTIFY targetChanged)
  Q_PROPERTY(QString targetKind READ targetKind NOTIFY targetChanged)
  // A point of the plane, and its unit normal, which points to the side kept: [x, y, z]
  Q_PROPERTY(QVariantList origin READ origin NOTIFY planeChanged)
  Q_PROPERTY(QVariantList normal READ normal NOTIFY planeChanged)
  // What a drag of a moving arrow lands on, in metres
  Q_PROPERTY(double step READ step NOTIFY targetChanged)
  Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
  Q_PROPERTY(VtkViewport *viewport READ viewport WRITE setViewport NOTIFY viewportChanged)

public:
  explicit SplitPlaneController(QObject *parent = nullptr);

  QString target() const { return m_target; }
  QString targetKind() const { return m_kind; }
  QVariantList origin() const;
  QVariantList normal() const;
  double step() const { return m_step; }
  bool active() const { return m_active; }
  void setActive(bool active);
  VtkViewport *viewport() const { return m_viewport; }
  void setViewport(VtkViewport *viewport);

  // The item cut, with its bounds [xmin, xmax, ymin, ymax, zmin, zmax]; a new one puts the
  // plane through its middle, keeping the normal
  Q_INVOKABLE void setTarget(const QString &id, const QString &kind, const QVariantList &bounds);
  Q_INVOKABLE void setOrigin(int axis, double value);
  // Any length; made a unit vector. A zero vector is refused.
  Q_INVOKABLE void setNormal(const QVariantList &normal);
  Q_INVOKABLE void setNormalComponent(int axis, double value);
  // The normal along x, y, or z (0, 1, 2), the way it pointed along that axis before
  Q_INVOKABLE void alignNormal(int axis);
  Q_INVOKABLE void flip();
  // Through the middle of the target's bounds
  Q_INVOKABLE void centre();
  // Turns the normal about the world's x, y, or z axis by degrees
  Q_INVOKABLE void rotate(int axis, double degrees);

signals:
  void targetChanged();
  void planeChanged();
  void activeChanged();
  void viewportChanged();

private:
  using Vec = std::array<double, 3>;
  void handleDragged(const QString &layer, int handle, double distance);
  void handleReleased();
  void pushScene();
  void changed();
  // Two unit vectors in the plane, at right angles, u × v = n
  std::array<Vec, 2> axes(const Vec &n) const;
  double radius() const;

  QPointer<VtkViewport> m_viewport;
  QList<QMetaObject::Connection> m_connections;
  QString m_target;
  QString m_kind;
  std::array<double, 6> m_bounds{-0.5, 0.5, -0.5, 0.5, -0.5, 0.5};
  Vec m_origin{0, 0, 0};
  Vec m_normal{1, 0, 0};
  double m_step = 0.001;
  bool m_active = false;
  // The plane as a drag started
  struct Start {
    Vec origin, normal, u, v;
  };
  std::optional<Start> m_dragStart;
};

#endif // SPLITPLANECONTROLLER_H
