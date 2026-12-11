#ifndef VTKVIEWPORT_H
#define VTKVIEWPORT_H

#include <QQuickVTKItem.h>
#include <QHash>
#include <QMutex>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>
#include <QSet>
#include <QVector3D>
#include <QVariantMap>

#include "SceneObjects.h"
#include "MeshSlice.h"

#include <vtkActor.h>
#include <vtkSmartPointer.h>

#include <atomic>
#include <memory>

struct LoadedStl;
struct LoadedMesh;
struct LoadTask;

struct ResultsScene;
struct CadScene;

class VtkViewport : public QQuickVTKItem {
  Q_OBJECT
  QML_ELEMENT
  // Camera orientation as unit vectors, updated after each render: camera to
  // focal point, and the screen's up direction
  Q_PROPERTY(QVector3D viewDirection READ viewDirection NOTIFY cameraChanged)
  Q_PROPERTY(QVector3D viewUp READ viewUp NOTIFY cameraChanged)
  Q_PROPERTY(bool geometryVisible READ geometryVisible NOTIFY displayChanged)
  Q_PROPERTY(bool meshVisible READ meshVisible NOTIFY displayChanged)
  Q_PROPERTY(QString geometryStyle READ geometryStyle NOTIFY displayChanged)
  Q_PROPERTY(QString meshStyle READ meshStyle NOTIFY displayChanged)
  // How opaque the see-through style ("transparent") draws geometry, CAD, and the mesh
  Q_PROPERTY(double seeThroughOpacity READ seeThroughOpacity NOTIFY displayChanged)
  Q_PROPERTY(QString mouseMode READ mouseMode NOTIFY displayChanged)
  Q_PROPERTY(bool gridVisible READ gridVisible NOTIFY displayChanged)
  // A debugging line in the view's corner: frames drawn in the last half second, each
  // frame's render time, and the triangles and lines of what is shown
  Q_PROPERTY(bool statsVisible READ statsVisible NOTIFY displayChanged)
  Q_PROPERTY(QString statsText READ statsText NOTIFY statsChanged)
  Q_PROPERTY(bool orthographic READ orthographic NOTIFY displayChanged)
  Q_PROPERTY(QString selectedStl READ selectedStl NOTIFY partSelectionChanged)
  Q_PROPERTY(QStringList selectedParts READ selectedParts NOTIFY partSelectionChanged)
  // What is selected for inspection, as SceneObjects keys ("body:<id>/<index>", "patch:<name>",
  // ...): by a click in the view (Ctrl+click adds or removes; outside the Geometry tab's part
  // selection), or from the project tree. Drawn with an outline and a glaze on top of the
  // scene, so it shows through what hides it.
  Q_PROPERTY(QStringList selectedObjects READ selectedObjects NOTIFY objectSelectionChanged)
  // How many objects were under the last click, and which of them it selected: clicking the
  // same spot again selects the next one behind
  Q_PROPERTY(int pickCount READ pickCount NOTIFY objectSelectionChanged)
  Q_PROPERTY(int pickIndex READ pickIndex NOTIFY objectSelectionChanged)
  // X-ray: some of the scene ghosted (see SceneObjects::Inspection); for the session
  Q_PROPERTY(bool xray READ xray NOTIFY inspectionChanged)
  Q_PROPERTY(double xrayOpacity READ xrayOpacity NOTIFY inspectionChanged)
  // "others", "geometry", or "mesh"
  Q_PROPERTY(QString xrayScope READ xrayScope NOTIFY inspectionChanged)
  Q_PROPERTY(bool ghostsPickable READ ghostsPickable NOTIFY inspectionChanged)
  // What is isolated, the rest hidden for a while without changing an eye; empty for none
  Q_PROPERTY(QStringList isolatedObjects READ isolatedObjects NOTIFY inspectionChanged)
  // {"<stl id>/<part>": true} for each part of an STL its eye in the tree hides; for the session
  Q_PROPERTY(QVariantMap hiddenParts READ hiddenParts NOTIFY hiddenPartsChanged)
  // Files being read for the scene, STLs and meshes: whether any are, how far they are
  // together (0 to 1, or -1 where this system cannot tell), what is being loaded, and
  // the step under way
  Q_PROPERTY(bool loading READ loading NOTIFY loadProgressChanged)
  Q_PROPERTY(double loadProgress READ loadProgress NOTIFY loadProgressChanged)
  Q_PROPERTY(QString loadTitle READ loadTitle NOTIFY loadProgressChanged)
  Q_PROPERTY(QString loadDetail READ loadDetail NOTIFY loadProgressChanged)

public:
  explicit VtkViewport(QQuickItem *parent = nullptr);
  ~VtkViewport() override;

  vtkUserData initializeVTK(vtkRenderWindow *renderWindow) override;

  // A new import, which is reported through stlImported if the file can be read. Both
  // read the file on a worker thread, and it appears once read.
  Q_INVOKABLE void importStl(const QString &id, const QString &path);
  // A file the project has already
  Q_INVOKABLE void showProjectStl(const QString &path);
  Q_INVOKABLE void clearActors();
  Q_INVOKABLE void setCameraView(const QString &view);
  // Looks at the scene from the side axis points to
  Q_INVOKABLE void viewFrom(const QVector3D &axis);
  QVector3D viewDirection() const { return m_viewDirection; }
  QVector3D viewUp() const { return m_viewUp; }
  // Fits the scene from the present direction
  Q_INVOKABLE void fitView();
  // What a left drag does: "rotate", "pan", or "zoom"
  Q_INVOKABLE void setMouseMode(const QString &mode);
  Q_INVOKABLE void setGridVisible(bool visible);
  // The view's background, grid, and labels in the light or the dark theme
  Q_INVOKABLE void setLightTheme(bool light);
  // Keeps the scene about the same size on screen
  Q_INVOKABLE void setOrthographic(bool orthographic);
  QString mouseMode() const { return m_mouseMode; }
  bool gridVisible() const { return m_gridVisible; }
  bool statsVisible() const { return m_statsVisible; }
  QString statsText() const { return m_statsText; }
  Q_INVOKABLE void setStatsVisible(bool visible);
  bool orthographic() const { return m_orthographic; }
  bool geometryVisible() const { return m_geometryVisible; }
  bool meshVisible() const { return m_meshVisible; }
  QString geometryStyle() const { return m_geometryStyle; }
  QString meshStyle() const { return m_meshStyle; }
  double seeThroughOpacity() const { return m_seeThroughOpacity; }
  // From 0.02 to 1; for the session
  Q_INVOKABLE void setSeeThroughOpacity(double opacity);
  // All the geometry at once; each actor's own setActorVisible still applies
  Q_INVOKABLE void setGeometryVisible(bool visible);
  Q_INVOKABLE void setMeshVisible(bool visible);
  // "solid" (one flat colour per surface), "shaded", "wireframe", or "transparent"
  // (see-through); the CAD layers' own surfaces follow it too
  Q_INVOKABLE void setGeometryStyle(const QString &style);
  // "solid", "shaded", "wireframe", or "transparent"
  Q_INVOKABLE void setMeshStyle(const QString &style);

  bool loading() const { return !m_tasks.isEmpty(); }
  double loadProgress() const { return m_loadProgress; }
  QString loadTitle() const { return m_loadTitle; }
  QString loadDetail() const { return m_loadDetail; }

  QString selectedStl() const { return m_selectedStl; }
  QStringList selectedParts() const { return m_selectedParts; }
  // While on, a click selects the solid under it, and Ctrl+click adds or removes one.
  // Turning it off empties the selection.
  Q_INVOKABLE void setPartSelectionEnabled(bool enabled);
  Q_INVOKABLE void selectParts(const QString &id, const QStringList &parts);
  Q_INVOKABLE void clearPartSelection();

  QStringList selectedObjects() const { return m_selectedObjects; }
  int pickCount() const { return m_pickCount; }
  int pickIndex() const { return m_pickIndex; }
  bool xray() const { return m_inspection.xray; }
  double xrayOpacity() const { return m_inspection.ghostOpacity; }
  QString xrayScope() const { return m_inspection.scope; }
  bool ghostsPickable() const { return m_inspection.ghostsPickable; }
  QStringList isolatedObjects() const { return m_inspection.isolated; }
  Q_INVOKABLE void selectObjects(const QStringList &keys);
  // Adds it to the selection, or takes it out
  Q_INVOKABLE void toggleObjectSelected(const QString &key);
  Q_INVOKABLE void clearObjectSelection();
  // The camera onto these, from where it looks now; none for the selection
  Q_INVOKABLE void focusObjects(const QStringList &keys);
  // Only these drawn, and what they hold, until endIsolation; none for the selection. The
  // tree's eyes keep what they say, and are drawn so again after.
  Q_INVOKABLE void isolateObjects(const QStringList &keys);
  Q_INVOKABLE void endIsolation();
  Q_INVOKABLE void setXray(bool on);
  // How opaque a ghost is, 0.02 to 0.6
  Q_INVOKABLE void setXrayOpacity(double opacity);
  Q_INVOKABLE void setXrayScope(const QString &scope);
  Q_INVOKABLE void setGhostsPickable(bool pickable);
  QVariantMap hiddenParts() const { return m_hiddenParts; }
  // Some parts of an STL shown or hidden, the rest of it as it is
  Q_INVOKABLE void setPartsVisible(const QString &id, const QStringList &parts, bool visible);
  // Parts that are one patch share its type's colour: {id: [{type, parts: [part, ...]}, ...]}
  Q_INVOKABLE void setPartGroups(const QVariantMap &groups);
  // {patch name: "inlet" | "outlet" | "wall" | "symmetry" | "patch" | "empty"}, which
  // colours the mesh's patches and the block preview's sides
  Q_INVOKABLE void setPatchTypes(const QVariantMap &types);
  // A multi-region mesh's patches (<region>/<patch>) each in its region's colour: the regions
  // as {name, color}, in order (an interface is drawn from the later region's side)
  Q_INVOKABLE void setRegionColors(const QVariantList &regions);
  // Each geometry's colour by its id (MeshWorkflow::geometryColors); none keeps the look
  // by patch type
  Q_INVOKABLE void setGeometryColors(const QVariantMap &colors);

  void addActor(const QString &id, vtkSmartPointer<vtkActor> actor);
  Q_INVOKABLE void removeActor(const QString &id);
  Q_INVOKABLE void setActorVisible(const QString &id, bool visible);
  // 1 is solid. Below any fading of the geometry as a whole.
  Q_INVOKABLE void setActorOpacity(const QString &id, double opacity);
  Q_INVOKABLE void renameActor(const QString &id, const QString &newId);
  Q_INVOKABLE void requestActorList();

  // The OpenFOAM mesh is kept apart from the imported geometry. A case whose mesh
  // is only in processor* is read from there. Only its boundary is read, on a worker;
  // the mesh shown stays until the new one is ready, and meshLoaded or meshLoadFailed
  // follows. A newer load, clearMesh, or a block preview drops one under way.
  Q_INVOKABLE void loadMesh(const QString &caseDirectory);
  Q_INVOKABLE void clearMesh();
  // Shows the feature edges and surfaces of .vtm files from FMSToVTK, which names its
  // files relative to caseDirectory; replaces any shown
  Q_INVOKABLE void showFeatureEdges(const QString &caseDirectory, const QStringList &vtmFiles);
  Q_INVOKABLE void clearFeatureEdges();
  // Shown with prefer, an interface is drawn instead of its other side (the same faces)
  Q_INVOKABLE void setMeshPatchVisible(const QString &patch, bool visible, bool prefer = true);
  // Draws a block before it is meshed, replacing the mesh on display: its six
  // named boundaries and cell divisions, from {x: [...], y: [...], z: [...]}. An
  // empty map draws nothing. A loaded mesh replaces the preview.
  Q_INVOKABLE void setBlockPreview(const QVariantMap &divisions);
  // The preview is hidden until asked for, whatever setBlockPreview is given
  Q_INVOKABLE void setBlockPreviewVisible(bool visible);
  // snappyHexMesh's settings in the scene, from {location: [x, y, z], radius}, and
  // regionMin and regionMax for a refinement box. An empty map draws nothing.
  Q_INVOKABLE void setSnappyMarkers(const QVariantMap &markers);
  // See-through and not pickable, for reaching what is behind the geometry
  Q_INVOKABLE void setGeometryFaded(bool faded);
  // Every STL hidden, over each one's own visibility and setGeometryVisible, while a section
  // shows a CAD layer of its own (Fluid Domain); the tree's eyes keep their state
  Q_INVOKABLE void setGeometryHidden(bool hidden);
  // The location in mesh's arrows; hidden ones cannot be dragged. Its sphere stays.
  Q_INVOKABLE void setLocationArrowsVisible(bool visible);
  // The location in mesh's sphere, for display only
  Q_INVOKABLE void setLocationSphereVisible(bool visible);
  // While id is set, a click picks a point on that STL and reports it through
  // pointPicked, instead of selecting parts: the depth-th surface along the click,
  // 1 being the nearest, so a wall behind another can be reached. Empty turns it off.
  Q_INVOKABLE void setPointPicking(const QString &id, int depth);
  // Spheres of this radius at [{point: [x, y, z], kind}], kind being "seed", "rim", or
  // "location"; an empty list removes them
  Q_INVOKABLE void setPickMarkers(const QVariantList &markers, double radius);
  // setFields regions, and the streamlines' seed source (a line or a rectangle too: SeedSource::scene),
  // drawn in the scene, each [{type, its selector's keys, stl,
  // stlCentre, scale, translate, handles: [{origin, direction, role}], active}] as
  // PhysicsSetup.selectorScene gives them: each shape see-through, and the active one's
  // arrows draggable, reported by regionHandleDragged. An STL is read on a worker, once
  // while it is unchanged. An empty list removes them.
  Q_INVOKABLE void setRegionMarkers(const QVariantList &regions);
  // The streamlines' seed source, drawn with the regions, as SeedSource::scene gives it (its
  // arrows when active), reported by seedHandleDragged; an empty map removes it
  Q_INVOKABLE void setSeedSourceMarker(const QVariantMap &source);
  // A CAD layer, by name ("project", "fluid"): its shapes in place of what the layer had,
  // and its handles, dragged and reported by cadHandleDragged. Null empties it.
  void setCadScene(const QString &layer, const std::shared_ptr<const CadScene> &scene);
  // Hidden, a layer neither shows nor is clicked
  Q_INVOKABLE void setCadLayerVisible(const QString &layer, bool visible);
  // While layer is set, a click reports what of it is under the pointer through
  // cadPicked, instead of selecting STL parts; empty turns it off
  Q_INVOKABLE void setCadPicking(const QString &layer);
  // The mesh faint and not pickable, so regions inside it show and their arrows can be
  // reached; display only, on top of its style
  Q_INVOKABLE void setMeshFaded(bool faded);
  // The patch the Boundary Conditions tab edits, in the selection's green and opaque, every
  // other patch faint, so it is clear which one it is; region names the region of a split
  // mesh, whose patches the view names <region>/<patch>. An empty patch ends it
  Q_INVOKABLE void setHighlightedPatch(const QString &region, const QString &patch);
  // A run's results, in place of the mesh: the patches coloured by a field, and any
  // contours, slice, and streamlines (see ResultsRequest). Read on a worker; the newest
  // request wins. resultsShown or resultsFailed follows.
  Q_INVOKABLE void showResults(const QVariantMap &request);
  // Back to the mesh as it was shown
  Q_INVOKABLE void clearResults();
  // How results are coloured and their legends placed, redrawing what is shown without
  // reading the case again: {colourMap: "rainbow"|"coolToWarm", levels, smooth,
  // orientation: "vertical"|"horizontal", location: "left"|"right"|"bottom"|"top",
  // format: "scientific"|"fixed", solidColour: "#rrggbb", leftInset (pixels behind the
  // panels), titles: {field: {label, unit}}}
  Q_INVOKABLE void setResultsStyle(const QVariantMap &style);
  // Meshing's slice: a plane across axis (0 x, 1 y, 2 z) at fraction of the mesh's extent
  // through its cells, each cell cut drawn as a polygon with its edges (MeshSlice). The
  // cells are read once, on a worker; moving the plane cuts again. meshSliceShown follows.
  Q_INVOKABLE void showMeshSlice(const QString &caseDirectory, int axis, double fraction);
  Q_INVOKABLE void clearMeshSlice();

protected:
  // Leaves out hover moves to where the pointer already was, which Qt Quick sends on every
  // frame anything in the window changes under a still pointer: QQuickVTKItem passes each
  // event to VTK as a dispatch, which renders the whole scene again
  bool event(QEvent *event) override;

signals:
  void cameraChanged();
  void displayChanged();
  void statsChanged();
  void partSelectionChanged();
  void objectSelectionChanged();
  void inspectionChanged();
  void hiddenPartsChanged();
  void actorListChanged(QStringList ids);
  void stlImported(QString path);
  // Every actor as {id: [xMin, xMax, yMin, yMax, zMin, zMax]}
  void actorBoundsChanged(QVariantMap bounds);
  // {cells, bounds, patches: [{name, faces}]}
  void meshLoaded(QVariantMap mesh);
  // The interfaces not drawn as their other side is (the same faces), by their names
  void coveredPatchesChanged(QStringList patches);
  void loadProgressChanged();
  void meshUnloaded();
  void meshLoadFailed(QString message);
  // An arrow of the block preview is being dragged, in the order xMin, xMax, yMin,
  // yMax, zMin, zMax; position is where the pointer would put that side
  void blockFaceDragged(int side, double position);
  // An arrow on the location in mesh is being dragged, along axis 0, 1, or 2
  void locationDragged(int axis, double position);
  // An arrow of the active region is being dragged: handle is its index in the region's
  // handles, distance how far the pointer has moved along its direction since the press
  void regionHandleDragged(int handle, double distance);
  // That drag has ended
  void regionHandleReleased();
  // The seed source's arrow, by its index in SeedSource::handles, moved distance along it
  // since the press; then released
  void seedHandleDragged(int handle, double distance);
  void seedHandleReleased();
  // A point picked on an STL, with the picked triangle's normal (out of the part) and
  // the STL's diagonal
  void pointPicked(QString id, QVector3D point, QVector3D normal, double diagonal);
  // A click in the CAD layer that picks: the key of what is under it, "" for nothing;
  // where in metres, and the surface's normal there
  void cadPicked(QString layer, QString key, QVector3D point, QVector3D normal);
  // A CAD handle is being dragged: its layer, its index in that layer's handles, and how far the
  // pointer has moved along it since the press, in metres
  void cadHandleDragged(const QString &layer, int handle, double distance);
  void cadHandleReleased();
  // {time, fields: [{name, components, range}], field, range}: what the results show
  void resultsShown(QVariantMap info);
  void resultsFailed(QString message);
  // {error, cells, at, axis, min, max}: the slice drawn, its place and the mesh's extent
  void meshSliceShown(QVariantMap info);

private slots:
  void onCameraTimerTick();

private:
  void loadStl(const QString &id, const QString &filePath, bool newImport);
  void finishMeshLoad(quint64 ticket, const std::shared_ptr<LoadedMesh> &loaded);
  // A file being read, shown in the progress until endTask
  std::shared_ptr<LoadTask> startTask(quint64 ticket, const QString &title, qint64 bytes);
  void endTask(quint64 ticket);
  void updateLoadProgress();
  void finishResults(quint64 ticket, const std::shared_ptr<ResultsScene> &scene);
  struct SliceRequest {
    QString caseDirectory;
    int axis = 2;
    double fraction = 0.5;
  };
  void startMeshSlice();
  void finishMeshSlice(quint64 ticket, const SliceRequest &request, const std::shared_ptr<MeshSlice::Cut> &cut);
  SliceRequest m_sliceRequest;
  bool m_sliceWanted = false;
  bool m_sliceRunning = false;
  quint64 m_sliceTicket = 0;
  std::shared_ptr<MeshSlice> m_meshSlicer = std::make_shared<MeshSlice>();
  quint64 m_resultsTicket = 0;
  // The scene shown, drawn again when the style changes
  std::shared_ptr<ResultsScene> m_resultsScene;
  QVariantMap m_resultsStyle;
  void drawResults();
  // On the GUI thread, once a worker has read the file
  void finishStlLoad(quint64 ticket, const QString &filePath, bool newImport,
                     const std::shared_ptr<LoadedStl> &loaded);
  // From the render thread: tells the GUI of a drag's newest position, once
  enum class DragKind { Face, Location, Region, Cad, Seed };
  void queueDrag(DragKind kind, int index, double position);

  QThreadPool m_loadPool;
  // Each id's newest load; a load whose ticket is no longer here is dropped
  QHash<QString, quint64> m_loading;
  quint64 m_nextLoad = 0;
  // The mesh load under way, if its ticket is in m_tasks
  quint64 m_meshTicket = 0;
  QHash<quint64, std::shared_ptr<LoadTask>> m_tasks;
  QTimer *m_progressTimer = nullptr;
  double m_loadProgress = 0;
  QString m_loadTitle;
  QString m_loadDetail;

  struct PendingDrag {
    int index = -1;
    double position = 0;
    bool queued = false;
  };
  QMutex m_dragMutex;
  // The layer of the CAD handle being dragged
  QString m_cadDragLayer;
  PendingDrag m_faceDrag;
  PendingDrag m_locationDrag;
  PendingDrag m_regionDrag;
  PendingDrag m_cadDrag;
  PendingDrag m_seedDrag;

  // The regions asked for last, drawn again once an STL they need is read; the STLs read
  // or being read, by path, size, and time
  QVariantList m_regionMarkers;
  QVariantMap m_seedMarker;
  QSet<QString> m_regionStls;

  // The newest block preview asked for, and whether drawing it is dispatched
  QVariantMap m_previewDivisions;
  bool m_previewQueued = false;

  void setCameraOrientation(const QVector3D &direction, const QVector3D &up);

  // From the render thread
  void reportPartSelection(const QString &id, const QStringList &parts);

  QString m_selectedStl;
  QStringList m_selectedParts;
  QStringList m_selectedObjects;
  int m_pickCount = 0;
  int m_pickIndex = -1;
  SceneObjects::Inspection m_inspection;
  QVariantMap m_hiddenParts;
  // The inspection's state to the render thread, which draws it again
  void sendInspection();
  // From the render thread: the selection, the click's candidates, and what is still isolated
  void reportObjects(const QStringList &selected, int count, int index, const QStringList &isolated);
  bool m_geometryVisible = true;
  bool m_meshVisible = true;
  QString m_geometryStyle = QStringLiteral("shaded");
  QString m_mouseMode = QStringLiteral("rotate");
  bool m_gridVisible = true;
  // As last sent to the render thread
  QVariantMap m_geometryColors;
  QVariantList m_regionColors;
  QPointF m_lastHover{-1e9, -1e9};
  bool m_statsVisible = false;
  QString m_statsText;
  QTimer *m_statsTimer = nullptr;
  qint64 m_statsSince = 0;
  void updateStats();

public:
  // Counted on the render thread, read by updateStats on the GUI thread
  struct FrameStats {
    std::atomic<int> frames{0};
    std::atomic<qint64> renderNs{0};
    std::atomic<qint64> slowestNs{0};
    std::atomic<qint64> triangles{-1};
    std::atomic<qint64> lines{0};
    std::atomic<bool> countPrimitives{true};
  };

private:
  std::shared_ptr<FrameStats> m_frameStats = std::make_shared<FrameStats>();
  bool m_lightTheme = false;
  bool m_orthographic = true;
  QString m_meshStyle = QStringLiteral("transparent");
  double m_seeThroughOpacity = 0.25;

  QVector3D m_viewDirection{0, 0, -1};
  QVector3D m_viewUp{0, 1, 0};
  QTimer *m_cameraTimer = nullptr;
  int m_animationSteps = 30;
  int m_currentStep = 0;

  double m_startPos[3] = {};
  double m_targetPos[3] = {};
  double m_startFocal[3] = {};
  double m_targetFocal[3] = {};
  double m_startViewUp[3] = {};
  double m_targetViewUp[3] = {};
  double m_startScale = 1.0;
  double m_targetScale = 1.0;

  void setStandardView(double posX, double posY, double posZ, double upX,
                       double upY, double upZ);
  void animateCameraTo(const double targetPos[3], const double targetFocal[3],
                       const double targetViewUp[3], double targetScale);
};

#endif // VTKVIEWPORT_H
