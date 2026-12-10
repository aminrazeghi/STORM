#ifndef FLUIDDOMAINCONTROLLER_H
#define FLUIDDOMAINCONTROLLER_H

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector3D>

#include <memory>
#include <mutex>

class ProjectManager;
class VtkViewport;
class CadView;
struct CadScene;

/**
 * Geometry's Fluid Domain section, as the QML singleton FluidDomain: fluidx's pipeline on a
 * STEP part of the project, ported from fluidx's own FluidxController. The part's bodies
 * are loaded, its openings found and plugged, the void between them extracted and cut into
 * regions, and the regions kept are the fluid, which addToProject saves as a CAD item of the
 * project with its ports. Each stage runs on a worker thread (busy meanwhile, cancel stops
 * it); edits are on the GUI thread. The view shows it as the CAD layer "fluid", whose clicks
 * and handle drags come back here.
 *
 * Lengths are fluidx's millimetres (the STEP reader's), the view's metres only in the view.
 * A build without fluidx has none of it: available is false and every call does nothing.
 */
class FluidDomainController : public QObject {
  Q_OBJECT
  Q_MOC_INCLUDE("VtkViewport.h")
  Q_PROPERTY(bool available READ available CONSTANT)
  // The part (a CAD id of the project) loaded, or ""
  Q_PROPERTY(QString part READ part NOTIFY modelChanged)
  // What the fluid is called in the project; <part>_fluid at first
  Q_PROPERTY(QString fluidName READ fluidName WRITE setFluidName NOTIFY fluidNameChanged)
  // The part's fluids in the project, as {id, current}: a part can enclose several, such as
  // a heat exchanger's tube side and shell side
  Q_PROPERTY(QVariantList partFluids READ partFluids NOTIFY partFluidsChanged)
  // Whether Add replaces a fluid of the part (fluidName is one) rather than adding one
  Q_PROPERTY(bool updatesFluid READ updatesFluid NOTIFY partFluidsChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
  Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
  Q_PROPERTY(QString stage READ stage NOTIFY progressChanged)
  Q_PROPERTY(QString status READ status NOTIFY statusChanged)
  Q_PROPERTY(bool hasModel READ hasModel NOTIFY modelChanged)
  Q_PROPERTY(bool hasResult READ hasResult NOTIFY resultChanged)
  // The result is the project's fluid, unchanged since it was added
  Q_PROPERTY(bool saved READ saved NOTIFY resultChanged)
  // [{index, name, closed, volume, faces, included}]
  Q_PROPERTY(QVariantList bodies READ bodies NOTIFY bodiesChanged)
  // [{id, body, radius, boreLength, through, escape, center, axis, enabled, user, userIndex,
  //   shape, width, height, leaking, regions}]
  Q_PROPERTY(QVariantList openings READ openings NOTIFY openingsChanged)
  // [{index, opening, shape, base, axis, xdir, radius, width, height, length}]
  Q_PROPERTY(QVariantList userPlugs READ userPlugs NOTIFY openingsChanged)
  // [{id, volume, area, valid, ports, kept}]
  Q_PROPERTY(QVariantList regions READ regions NOTIFY resultChanged)
  Q_PROPERTY(QStringList warnings READ warnings NOTIFY resultChanged)
  Q_PROPERTY(double fluidVolume READ fluidVolume NOTIFY resultChanged)
  // Ports the kept fluid has, as the patches its STL will have: [name, ...]
  Q_PROPERTY(QStringList ports READ ports NOTIFY resultChanged)
  // fluidx's settings, {key: value}, as Settings' members
  Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
  // "largest", "ported", "all", or "ids"
  Q_PROPERTY(QString keepMode READ keepMode WRITE setKeepMode NOTIFY resultChanged)
  // The user plug whose handles show, or -1
  Q_PROPERTY(int selectedPlug READ selectedPlug WRITE setSelectedPlug NOTIFY selectionChanged)
  // The opening shown in cyan, or -1
  Q_PROPERTY(int highlightedOpening READ highlightedOpening WRITE setHighlightedOpening NOTIFY selectionChanged)
  // While on, a click on a body plugs the opening next to it
  Q_PROPERTY(bool picking READ picking WRITE setPicking NOTIFY pickingChanged)
  // While on, a click on a flat face plugs every opening in it (a grille's slots, a
  // perforated plate's holes), as plugs of the user's
  Q_PROPERTY(bool pickingFace READ pickingFace WRITE setPickingFace NOTIFY pickingChanged)
  // The section shows: the view shows this layer and its clicks come here
  Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
  Q_PROPERTY(VtkViewport *viewport READ viewport WRITE setViewport NOTIFY viewportChanged)
  // What the view shows, for the session (the view's options box, as fluidx's): bodies,
  // bodyOpacity (0.05 to 1; until set, 0.35, or 0.12 once there are regions), edges,
  // excluded (bodies left out), plugs, fluid (regions kept), otherRegions, fillers
  Q_PROPERTY(QVariantMap view READ view NOTIFY viewChanged)

public:
  explicit FluidDomainController(QObject *parent = nullptr);
  ~FluidDomainController() override;

  void setProject(ProjectManager *project);
  void setCadView(CadView *view) { m_cadView = view; }

  bool available() const;
  QString part() const { return m_part; }
  QString fluidName() const { return m_fluidName; }
  void setFluidName(const QString &name);
  bool busy() const { return m_busy; }
  double progress() const;
  QString stage() const;
  QString status() const { return m_status; }
  bool hasModel() const;
  bool hasResult() const;
  bool saved() const { return m_saved; }
  QVariantList bodies() const;
  QVariantList openings() const;
  QVariantList userPlugs() const;
  QVariantList regions() const;
  QStringList warnings() const;
  double fluidVolume() const;
  QStringList ports() const;
  QVariantMap settings() const;
  QString keepMode() const;
  void setKeepMode(const QString &mode);
  int selectedPlug() const { return m_selectedPlug; }
  void setSelectedPlug(int index);
  int highlightedOpening() const { return m_highlighted; }
  void setHighlightedOpening(int id);
  bool picking() const { return m_picking; }
  void setPicking(bool picking);
  bool pickingFace() const { return m_pickingFace; }
  void setPickingFace(bool picking);
  bool active() const { return m_active; }
  void setActive(bool active);
  VtkViewport *viewport() const { return m_viewport; }
  void setViewport(VtkViewport *viewport);

  // Loads the part, a CAD id of the project, then finds its openings; a fluid the
  // project has of it brings back its settings, openings left open, plugs, bodies left
  // out, and regions. The part loaded already stays as it is.
  // fluid: which of the part's fluids to open as it was made; its first without one
  Q_INVOKABLE void open(const QString &part, const QString &fluid = QString());
  // Another fluid of the same part: a free name, the extraction kept, to keep other regions
  Q_INVOKABLE void newFluid();
  // One of the part's fluids, opened again as it was made
  Q_INVOKABLE void openFluid(const QString &fluid);
  QVariantList partFluids() const;
  bool updatesFluid() const;
  // Forgets the part, as when the project closes
  Q_INVOKABLE void close();
  Q_INVOKABLE void detectOpenings();
  Q_INVOKABLE void run();
  Q_INVOKABLE void cancel();
  // Saves the fluid and its ports into the project as the CAD item fluidName, in place of
  // the part for meshing, as an operation of the undo history
  Q_INVOKABLE void addToProject();

  Q_INVOKABLE void setBodyIncluded(int index, bool included);
  Q_INVOKABLE void setOpeningEnabled(int id, bool enabled);
  Q_INVOKABLE void toggleOpening(int id);
  Q_INVOKABLE void setRegionKept(int id, bool kept);
  Q_INVOKABLE void toggleRegion(int id);
  Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);
  // "all", "none", "invert"; openings also "through" (unticks through-holes)
  Q_INVOKABLE void selectBodies(const QString &mode);
  Q_INVOKABLE void selectOpenings(const QString &mode);
  Q_INVOKABLE void selectRegions(const QString &mode);
  // A plug in the middle of the model, to move into place: "cylinder" or "box"
  Q_INVOKABLE void addPlug(const QString &shape);
  // changes: any of shape, base, axis, xdir ([x, y, z]), radius, width, height, length
  Q_INVOKABLE void updateUserPlug(int index, const QVariantMap &changes);
  Q_INVOKABLE void removeUserPlug(int index);
  Q_INVOKABLE void removeUserPlugs();
  // key as in view; a bool, or bodyOpacity's number
  Q_INVOKABLE void setViewOption(const QString &key, const QVariant &value);
  QVariantMap view() const;

signals:
  void modelChanged();
  void fluidNameChanged();
  void partFluidsChanged();
  void busyChanged();
  void progressChanged();
  void statusChanged();
  void bodiesChanged();
  void openingsChanged();
  void resultChanged();
  void settingsChanged();
  void selectionChanged();
  void pickingChanged();
  void activeChanged();
  void viewportChanged();
  void viewChanged();
  void errorOccurred(const QString &message);
  // The fluid is in the project as this CAD item
  void added(const QString &id);

private:
  void picked(const QString &layer, const QString &key, const QVector3D &point);
  void handleDragged(const QString &layer, int handle, double distance);
  void handleReleased();
  void plugAt(double x, double y, double z, int body);
  // A plug for each opening of the face at the point, in the CAD's millimetres
  void plugFaceAt(double x, double y, double z, int body);
  void rebuildScene(bool fit = false);
  void pushScene();
  void openingsEdited();
  void setBusy(bool busy);
  void setStatus(const QString &status);
  void markUnsaved();
  template <class F> void runAsync(const QString &what, F &&work);

  struct State;
  std::unique_ptr<State> d;
  QPointer<ProjectManager> m_project;
  QPointer<CadView> m_cadView;
  QPointer<VtkViewport> m_viewport;
  QList<QMetaObject::Connection> m_viewportConnections;
  QString m_part;
  QString m_fluidName;
  QString m_status;
  bool m_busy = false;
  bool m_saved = false;
  bool m_active = false;
  bool m_picking = false;
  bool m_pickingFace = false;
  int m_selectedPlug = -1;
  int m_highlighted = -1;
  std::shared_ptr<const CadScene> m_scene;
  // The view's options
  bool m_showBodies = true;
  bool m_showEdges = true;
  bool m_showExcluded = true;
  bool m_showPlugs = true;
  bool m_showFluid = true;
  bool m_showOtherRegions = true;
  bool m_showFillers = true;
  // A part is loaded but the view's options leave nothing of it drawn
  bool m_sceneEmpty = false;
  // Set by the user, else the default for whether there are regions
  double m_bodyOpacity = -1;
  double bodyOpacity() const;
};

#endif // FLUIDDOMAINCONTROLLER_H
