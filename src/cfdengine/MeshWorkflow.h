#ifndef MESHWORKFLOW_H
#define MESHWORKFLOW_H

#include "CadOrientation.h"
#include "CaseModel.h"
#include "CheckMeshReport.h"
#include "StlFile.h"
#include "SurfaceCheckReport.h"

#include <QObject>
#include <QSet>
#include <QThreadPool>
#include <QMap>
#include <QStringList>
#include <QVector>
#include <QDateTime>
#include <QJsonValue>
#include <QVariantMap>

#include <functional>
#include <memory>
#include <optional>

class FoamJobRunner;
class QTemporaryDir;
class QThread;
class ProjectManager;
class History;
class Operation;
class IForkAdapter;

/**
 * MeshWorkflow — the steps from an imported STL to a checked mesh, by blockMesh
 * alone, with snappyHexMesh around the STLs, or with cfMesh from the closed STLs,
 * or from an imported mesh.
 * The domain is autosized around the selected STL, and can then be edited; a
 * domain saved with a project is kept when it is reopened.
 */
class MeshWorkflow : public QObject {
  Q_OBJECT

  Q_PROPERTY(QStringList stlNames READ stlNames NOTIFY stlChanged)
  Q_PROPERTY(QString selectedStl READ selectedStl WRITE selectStl NOTIFY stlChanged)
  Q_PROPERTY(QVariantList stlPatches READ stlPatches NOTIFY stlPatchesChanged)
  Q_PROPERTY(QVariantMap stlParts READ stlParts NOTIFY stlPartsChanged)
  Q_PROPERTY(QVariantMap domain READ domain NOTIFY domainChanged)
  Q_PROPERTY(int autosizePercent READ autosizePercent WRITE setAutosizePercent NOTIFY autosizePercentChanged)
  Q_PROPERTY(QString domainError READ domainError NOTIFY domainChanged)
  Q_PROPERTY(QVariantMap preview READ preview NOTIFY domainChanged)
  Q_PROPERTY(QString blockedReason READ blockedReason NOTIFY availabilityChanged)
  Q_PROPERTY(bool busy READ isBusy NOTIFY availabilityChanged)
  // An example's snappyHexMesh, waiting for its STLs to be read (their bounds come from
  // the view) before it starts
  Q_PROPERTY(bool exampleMeshWaiting READ exampleMeshWaiting NOTIFY availabilityChanged)
  Q_PROPERTY(bool hasMesh READ hasMesh NOTIFY availabilityChanged)
  Q_PROPERTY(QVariantMap importedMesh READ importedMesh NOTIFY availabilityChanged)
  // Every mesh format OpenFOAM can convert, as MeshImport::describe gives them for the
  // OpenFOAM in use: whether it has the converter, and why not
  Q_PROPERTY(QVariantList meshImportFormats READ meshImportFormats NOTIFY meshImportFormatsChanged)
  Q_PROPERTY(QVariantMap checkReport READ checkReport NOTIFY checkReportChanged)
  Q_PROPERTY(QString meshMethod READ meshMethod NOTIFY availabilityChanged)
  Q_PROPERTY(QVariantMap snappy READ snappy NOTIFY snappyChanged)
  Q_PROPERTY(QVariantList snappyPatches READ shownSnappyPatches NOTIFY snappyPatchesChanged)
  Q_PROPERTY(QVariantList snappySurfaces READ snappySurfaces NOTIFY snappySurfacesChanged)
  Q_PROPERTY(QString snappyBlockedReason READ snappyBlockedReason NOTIFY snappyChanged)
  Q_PROPERTY(QString locationWarning READ locationWarning NOTIFY snappyChanged)
  Q_PROPERTY(QVariantMap snappyMarkers READ snappyMarkers NOTIFY snappyChanged)
  // Each geometry's colour by its id (an STL's, a CAD item's), with two or more: its
  // region's, or one no region has; empty with one geometry
  Q_PROPERTY(QVariantMap geometryColors READ shownGeometryColors NOTIFY geometryColorsChanged)
  // Multi-region meshing: every region (the default first, index -1) as {index, name,
  // type, location, hasLocation, geometry, color, kept}; empty for one region
  Q_PROPERTY(QVariantList meshRegions READ meshRegions NOTIFY snappyChanged)
  // The region whose point the arrows, keys, and Location's fields move: -1 the default
  Q_PROPERTY(int activeRegion READ activeRegion WRITE setActiveRegion NOTIFY activeRegionChanged)
  // What the last multi-region mesh came out as (MeshRegionReport), empty without one
  Q_PROPERTY(QVariantMap regionReport READ regionReport NOTIFY regionReportChanged)
  Q_PROPERTY(QVariantMap patchMerging READ patchMerging NOTIFY patchMergingChanged)
  Q_PROPERTY(QStringList meshWarnings READ meshWarnings NOTIFY snappySurfacesChanged)
  Q_PROPERTY(QVariantList snappySteps READ snappySteps NOTIFY availabilityChanged)
  Q_PROPERTY(QVariantList meshViews READ meshViews NOTIFY availabilityChanged)
  Q_PROPERTY(QString shownMeshView READ shownMeshView NOTIFY availabilityChanged)
  Q_PROPERTY(bool hasSnappyMesh READ hasSnappyMesh NOTIFY availabilityChanged)
  Q_PROPERTY(bool meshDecomposed READ meshDecomposed NOTIFY availabilityChanged)
  Q_PROPERTY(bool canMergeSteps READ canMergeSteps NOTIFY availabilityChanged)
  Q_PROPERTY(QVariantMap cfMesh READ cfMesh NOTIFY cfMeshChanged)
  Q_PROPERTY(QVariantList cfMeshSurfaces READ cfMeshSurfaces NOTIFY cfMeshChanged)
  Q_PROPERTY(QString cfMeshBlockedReason READ cfMeshBlockedReason NOTIFY cfMeshChanged)
  // The Meshing tab's method: "snappyHexMesh", "cfMesh", or "" without a project
  Q_PROPERTY(QString meshingMethod READ meshingMethodName NOTIFY meshingMethodChanged)
  // Whether renumberMesh orders every mesh made before it is checked, for any method
  Q_PROPERTY(bool renumberMesh READ renumberMesh WRITE setRenumberMesh NOTIFY renumberMeshChanged)
  Q_PROPERTY(QVariantList meshingMethods READ meshingMethods NOTIFY meshingMethodChanged)
  Q_PROPERTY(QVariantList meshingTools READ meshingTools NOTIFY meshingMethodChanged)
  Q_PROPERTY(QString meshingBlockedReason READ meshingBlockedReason NOTIFY meshingBlockedReasonChanged)
  // What the job under way is doing, in words ("Snapping to the surfaces…"); empty when
  // idle. stepsLeft counts the jobs queued after it.
  Q_PROPERTY(QString stepLabel READ stepLabel NOTIFY stepLabelChanged)
  Q_PROPERTY(int stepsLeft READ stepsLeft NOTIFY stepLabelChanged)
  // What meshing with the method in use needs, each with its state and the section to fix it
  Q_PROPERTY(QVariantList meshingReadiness READ meshingReadiness NOTIFY readinessChanged)

public:
  MeshWorkflow(ProjectManager *project, FoamJobRunner *runner, QObject *parent = nullptr);
  ~MeshWorkflow() override;

  QStringList stlNames() const { return m_stlBounds.keys(); }
  QString selectedStl() const { return m_selectedStl; }
  /** Every patch made from an STL as {stl, name, type, parts, rest}. */
  QVariantList stlPatches() const;
  QVariantMap domain() const;
  int autosizePercent() const;
  /** Used by the next autosize; the current domain does not change. */
  void setAutosizePercent(int percent);
  QString domainError() const;
  /** Cell divisions of the current settings as {x: [...], y: [...], z: [...]};
   *  empty if they are not valid. */
  QVariantMap preview() const;
  /** Why a mesh cannot be generated now; empty if it can. */
  QString blockedReason() const;
  bool isBusy() const { return m_step != Step::None; }
  bool hasMesh() const;
  /** The mesh's source as {file, scale}; empty unless the mesh was imported. */
  QVariantMap importedMesh() const;
  QVariantMap checkReport() const { return m_report; }
  /** "blockMesh" or "snappyHexMesh": how the case's mesh was last generated. */
  QString meshMethod() const;
  QVariantMap snappy() const;
  /** Each project STL as {file, patch}, with {report} once it has been checked. */
  QVariantList snappySurfaces() const;
  // Every patch a mesh can have, each as {name, kind, type, stl, refinable, refine,
  // levelMin, levelMax, layersOn, layersOwn, layers}: an STL's patches ("patch"), or
  // the whole STL if it has none ("stl"), then the domain's sides ("side") that the
  // user has named, as ones still at their default are not meant as anything
  QVariantList snappyPatches() const;
  // What QML reads: kept until snappyPatchesChanged, as each row of the tables and of the
  // project tree reads it again on every change (18,000 times opening 42 parts)
  QVariantList shownSnappyPatches() const;
  QString snappyBlockedReason() const;
  /** Set when the location is within an STL's bounding box, where it may be inside
   *  the STL. snappyHexMesh would then mesh the inside, and report success. */
  QString locationWarning() const;
  /** What to draw for the settings: {location, radius, regionMin, regionMax}. */
  QVariantMap snappyMarkers() const;
  /** What the last snappyHexMesh run's mesh shows went wrong, though it exited 0. */
  QStringList meshWarnings() const { return m_meshWarnings; }

  /** Each separate step in order as {id, label, done, available}. */
  QVariantList snappySteps() const;
  /** The meshes that can be displayed as {id, label}: "current" is the case's mesh,
   *  and the others are copies kept in meshSteps/. */
  QVariantList meshViews() const;
  QString shownMeshView() const { return m_shownMeshView; }
  /** Whether the case's mesh came from snappyHexMesh. */
  bool hasSnappyMesh() const;
  /** Whether the mesh exists only in processor*, not yet reconstructed. */
  bool meshDecomposed() const;
  bool canMergeSteps() const;

  /** cfMesh's sizes in use as {maxCellSize, boundaryCellSize, maxAutomatic,
   *  boundaryAutomatic}: an automatic size is worked out from the STLs. */
  QVariantMap cfMesh() const;
  /** Each project STL as {id, closed, solids, triangles, openEdges, nonManifoldEdges,
   *  misorientedEdges, patches, message}: what cfMesh would take from it. */
  QVariantList cfMeshSurfaces() const;
  /** Why cfMesh cannot mesh now; empty if it can. */
  QString cfMeshBlockedReason() const;
  /** The name in constant/triSurface of each STL file, in order: valid for
   *  OpenFOAM, unique, and different from every block patch, as each becomes a
   *  patch. */
  static QStringList surfaceNames(const QStringList &stlFiles, const BlockMeshSettings &domain);

  /** The project's meshing method; None without a case. */
  MeshingMethod meshingMethod() const;
  QString meshingMethodName() const { return meshingMethodId(meshingMethod()); }
  /** Every method as {id, label, available, why}: why says what an unavailable one needs. */
  QVariantList meshingMethods() const;
  /** The current method's own sections, in the ribbon's order, as {id, label, icon,
   *  enabled}; the actions every method shares are not among them. */
  QVariantList meshingTools() const;
  /** Why the current method cannot generate now; empty if it can. */
  QString meshingBlockedReason() const;
  QString stepLabel() const;
  int stepsLeft() const { return static_cast<int>(m_jobs.size()); }
  /** Each as {id, label, state, detail, tab, tool, action}: state is ok, warning, blocked,
   *  or pending (waiting on an earlier item); tab and tool name the section to open, or
   *  with action the command to run. */
  QVariantList meshingReadiness() const;
  /** Whether cfMesh's programs are in the OpenFOAM in use; true until told. */
  void setCfMeshAvailable(bool available);
  /** The OpenFOAM in use, as its etc/bashrc or directory, for which mesh converters it
   *  has. Until told, OpenCFD's names, each taken as there. */
  void setInstallation(const QString &path);
  QVariantList meshImportFormats() const;
  /** Sets the project's method, keeping every method's settings and the mesh in the
   *  case. Refused for an unknown or unavailable method, or without a case. */
  Q_INVOKABLE bool setMeshingMethod(const QString &method);
  /** What switching to method means for the mesh in the case, to confirm first; empty
   *  when nothing (no mesh, an imported one, or one this method made). */
  Q_INVOKABLE QString methodSwitchWarning(const QString &method) const;
  /** Generates with the current method: snappyHexMesh's whole run, or cfMesh. */
  Q_INVOKABLE void generateWithMethod();

  /** All imported STLs as {name: [xMin, xMax, yMin, yMax, zMin, zMax]}. */
  Q_INVOKABLE void setStlBounds(const QVariantMap &bounds);
  void selectStl(const QString &name);
  /** Replaces the current bounds with the selected STL's plus the margin. */
  Q_INVOKABLE void autosize();
  /** kind is "min", "max", "cells", or "grading"; axis is 0, 1, or 2. A cell
   *  count that is not a whole number is ignored. */
  Q_INVOKABLE void setDomainValue(const QString &kind, int axis, double value);

  /** Moves one side of the block along its axis, in the order xMin, xMax, yMin,
   *  yMax, zMin, zMax. For dragging: the position is rounded to a tidy value and
   *  stops short of the opposite side. */
  Q_INVOKABLE void moveFace(int side, double position);
  /** Names the patch of one side of the block, in the order xMin, xMax, yMin,
   *  yMax, zMin, zMax. Sides with the same name form one patch. */
  Q_INVOKABLE void setPatchName(int side, const QString &name);

  /** Writes the dictionaries and runs blockMesh. A blockMeshDict changed outside
   *  STORM is kept, and overwriteConfirmationRequired emitted, unless overwrite
   *  is true. */
  Q_INVOKABLE void generateMesh(bool overwrite = false);
  bool exampleMeshWaiting() const { return m_exampleMeshWaiting; }
  Q_INVOKABLE void checkMesh();
  /** Sets one cfMesh setting by its path in the settings' JSON, such as "maxCellSize",
   *  "localRefinement.0.cellSize", or "boundaryLayers.nLayers". A null value removes the
   *  key, which is the default. Bad paths are reported, and the settings are kept. */
  Q_INVOKABLE void setCfMeshField(const QString &path, const QVariant &value);
  /** The same for a list or an object, given as JSON text. */
  Q_INVOKABLE void setCfMeshJson(const QString &path, const QString &json);
  /** The cfMesh patch a part of an STL belongs to. */
  Q_INVOKABLE QString cfMeshPatchOf(const QString &stl, const QString &part) const;
  /** Which settings list is taking patches picked in the view, or empty for none. */
  Q_PROPERTY(QString cfMeshPickTarget READ cfMeshPickTarget NOTIFY cfMeshPickChanged)
  QString cfMeshPickTarget() const { return m_cfMeshPickTarget; }
  Q_INVOKABLE void setCfMeshPickTarget(const QString &target);
  /** A part clicked in the view: its patch goes to the list being picked for. */
  Q_INVOKABLE void pickCfMeshPart(const QString &stl, const QString &part);
  /** Runs improveMeshQuality on the mesh in the case, with the options in the settings,
   *  then checkMesh. */
  Q_INVOKABLE void improveCfMesh();
  /** Runs renumberMesh -overwrite on the mesh in the case, however it was made or
   *  imported (in parallel while it is decomposed), then checkMesh, as an operation of the
   *  undo history. It orders the cells so the matrices' bandwidth is small, which the
   *  solver's linear solvers run faster with; the cells themselves stay as they are. */
  Q_INVOKABLE void renumberCurrentMesh();
  bool renumberMesh() const;
  /** Saved with the project: whether each mesh generated (blockMesh, snappyHexMesh in
   *  one run or at Merge, cfMesh, Improve Mesh) is renumbered before it is checked. */
  void setRenumberMesh(bool renumber);
  /** For each STL, writes its feature edges with surfaceFeatureEdges at the settings'
   *  angle, checks them with checkSurfaceMesh, and converts them with FMSToVTK for
   *  display. featureEdgesReady follows the last one. */
  Q_INVOKABLE void extractFeatureEdges();
  /** Writes system/meshDict and the surfaces, runs cartesianMesh in serial, then
   *  checkMesh. Files changed outside STORM are handled as in generateMesh. */
  Q_INVOKABLE void generateCfMesh(bool overwrite = false);
  /** Checks an imported STL's surface and reports it through stlClosureReported:
   *  later if it is not checked yet, as a worker thread reads the file. */
  Q_INVOKABLE void reportStlClosure(const QString &id);
  /** Whether a worker is checking an STL's closure, which cfMeshSurfaces and
   *  cfMeshBlockedReason then say; cfMeshChanged follows each check. */
  bool isCheckingStls() const { return !m_closureChecks.isEmpty(); }
  /** Runs surfaceCheck on each STL, blockMesh, the feature utility, snappyHexMesh,
   *  and checkMesh, stopping at the first failure. Files changed outside STORM
   *  are handled as in generateMesh. */
  Q_INVOKABLE void generateSnappyMesh(bool overwrite = false);
  /** Runs one step on its own: "block" (with the surface checks and feature
   *  utility), then "castellated", "snapped", and "layers", each starting from a copy
   *  of the mesh before it, so a step can be repeated. Later steps' meshes are
   *  deleted. Files changed outside STORM are handled as in generateMesh. */
  Q_INVOKABLE void runSnappyStep(const QString &step, bool overwrite = false);
  /** Makes the last step's mesh the case's only snappyHexMesh mesh, deleting the
   *  copies of the steps, and checks it. */
  Q_INVOKABLE void mergeSnappySteps();
  /** Puts a mesh left in processor* into constant/polyMesh. */
  Q_INVOKABLE void reconstructMesh();
  /** Displays one of meshViews. */
  Q_INVOKABLE void showMeshView(const QString &id);
  /** Repeats the generation that emitted overwriteConfirmationRequired, replacing
   *  the files. */
  Q_INVOKABLE void confirmOverwrite();

  /** kind is a whole-number or decimal key of the snappy property; a whole-number
   *  key given anything else is ignored. */
  Q_INVOKABLE void setSnappyValue(const QString &kind, double value);
  /** "addLayers", "reconstruct", "separateSteps", or "hasRegion", which starts with
   *  a box around the STLs. */
  Q_INVOKABLE void setSnappyOption(const QString &kind, bool enabled);
  Q_INVOKABLE void setLocationInMesh(int axis, double value);
  /** For dragging: moves the location along an axis, to the nearest of a set of
   *  positions inside the domain that stay off a uniform block's cell faces at
   *  every refinement level, as a point on a face is not usable. */
  Q_INVOKABLE void moveLocation(int axis, double position);
  /** Moves the location one block cell along an axis, or an eighth of one if fine.
   *  direction is 1 or -1. */
  Q_INVOKABLE void nudgeLocation(int axis, int direction, bool fine);
  /** Goes back to the automatic location. */
  Q_INVOKABLE void resetLocationInMesh();

  // Multi-region meshing (see SnappySettings::regions)
  QVariantList meshRegions() const;
  int activeRegion() const { return m_activeRegion; }
  void setActiveRegion(int index);
  QVariantMap regionReport() const { return m_regionReport; }
  // A region of its own point, starting at the active region's; makes the mesh
  // multi-region. Returns its index, or -1
  Q_INVOKABLE int addMeshRegion(const QString &type);
  Q_INVOKABLE void removeMeshRegion(int index);
  // name or type, of a region or (-1) the default, whose kept is whether it is meshed
  Q_INVOKABLE void setMeshRegionValue(int index, const QString &key, const QVariant &value);
  // A geometry's region: "fluid" or "solid", named after it, its point found inside its
  // STL; empty removes it
  Q_INVOKABLE void setGeometryRegion(const QString &id, const QString &type);
  // The same for several at once, saved once
  void setGeometryRegions(const QStringList &ids, const QString &type);
  Q_INVOKABLE QString geometryRegion(const QString &id) const;
  // A CAD item's bodies, read on a worker, then cadBodiesListed(id, [{index, name, volume}])
  Q_INVOKABLE void listCadBodies(const QString &id);
  // Some of a CAD item's bodies (listCadBodies' indices) as a part of their own, name, in
  // the region given ("fluid", "solid", or none), the item no longer meshed; on a worker,
  // then cadBodiesAdded(name), empty on failure. An operation of the undo history
  // merge: one body of their union, without the faces between them
  Q_INVOKABLE void addCadBodies(const QString &id, const QVariantList &indices, const QString &name, const QString &region,
                                bool merge = false);
  // Each of these bodies a part of its own, named as in the CAD (made an OpenFOAM word, unique
  // in the project: "Fin 3" is Fin_3), all in the region given: for an assembly of 50 parts,
  // without naming each. One read of the file and one operation of the undo history; then
  // cadBodiesAddedApart with their names, empty on failure
  Q_INVOKABLE void addCadBodiesApart(const QString &id, const QVariantList &indices, const QString &region);
  // Bodies of a CAD part (listCadBodies' indices, the view's and the tree's too) deleted from
  // its STEP file, such as an assembly's bolts and nuts, or two or more combined into one
  // body (their union), on a worker and as an operation of the undo history. Its STL, if it
  // has one, is then older than it. cadBodiesEdited follows, with empty text on failure
  Q_INVOKABLE void removeCadBodies(const QString &id, const QVariantList &indices);
  Q_INVOKABLE void combineCadBodies(const QString &id, const QVariantList &indices);
  // A CAD part's STEP file turned so that axis ("+x", "-x", "+y", "-y", "-z") of the file as it
  // is now points up (+z), as an operation of the undo history; cadTurned follows. An import
  // does this by itself where the STEP header names a program whose up is not z
  // (CadOrientation), such as SolidWorks or Inventor, which model with y up
  Q_INVOKABLE void turnCadUp(const QString &id, const QString &axis);
  // A CAD part turned by degrees (90, -90, 180) about the axis "x", "y", or "z" through the
  // origin, right-handed, the same way: for a file whose header says nothing of its up
  Q_INVOKABLE void rotateCad(const QString &id, const QString &about, int degrees);
  // The regions of a split mesh (constant/<region>/polyMesh that splitMeshRegions wrote), as
  // {name, type (fluid or solid, as meshed), patches, patchTypes (by name, the mesh's)};
  // empty for a mesh of one region
  QVariantList meshRegionPatches() const;
  // splitMeshRegions on the mesh there is, and the report (after step by step)
  Q_INVOKABLE void splitRegions();
  // Merging patches of a split mesh's regions (createPatch), as snappyHexMesh leaves a few
  // faces under other geometries' patch names where surfaces nearly touch:
  // {enabled, faces (mergeSmallWalls' limit), saved: [{region, into, patches}],
  //  regions: [{name, patches: [{name, type, faces, interface, conditions, small}]}],
  //  due: [{region, into, patches}] (what Merge Now would do), split (a split mesh is there)}
  QVariantMap patchMerging() const;
  // Every wall patch below faces (and with no condition of its own) into its region's
  // walls, after each split; saved with the project
  Q_INVOKABLE void setMergeSmallWalls(bool enabled, int faces);
  // The merges due on the mesh there is, now: the saved ones and the small walls
  Q_INVOKABLE void mergePatchesNow();
  // Patches of one region into one (into: an existing patch of theirs, or a new name),
  // now and after each split; an operation of the undo history
  Q_INVOKABLE bool mergeMeshPatches(const QString &region, const QStringList &patches, const QString &into);
  // A saved merge is no longer repeated after a split (the mesh stays as it is)
  Q_INVOKABLE void forgetPatchMerge(int index);
  // The colour regions are drawn in, by their index among meshRegions
  static QString regionColor(int position);
  QVariantMap geometryColors() const;
  // What QML reads: worked out again when a geometry, a CAD item, or a region changes, and
  // geometryColorsChanged only when they differ (42 STLs reporting their bounds as they load
  // asked for them 33,000 times, each reading every CAD item)
  QVariantMap shownGeometryColors() const;
  /** kind is "min" or "max". */
  Q_INVOKABLE void setRefinementBox(const QString &kind, int axis, double value);

  /** These edit the project's copy of an STL with surfaceTransformPoints, replacing
   *  it only if the tool succeeded and wrote something; the imported original is
   *  not involved. id is the file's base name. Factors must be above zero, as a
   *  negative one would turn the surface inside out. */
  // One patch's own levels, from the project's until now. Kept valid: raising the
  // minimum above the maximum raises the maximum too, and the reverse.
  Q_INVOKABLE void setPatchLevel(const QString &patch, const QString &which, int level);
  Q_INVOKABLE void resetPatchLevels(const QString &patch);
  // One patch's own layers; 0 is none, even on a wall
  Q_INVOKABLE void setPatchLayers(const QString &patch, int layers);
  Q_INVOKABLE void resetPatchLayers(const QString &patch);
  // Every side of that name
  Q_INVOKABLE bool renameBlockPatch(const QString &name, const QString &newName);
  Q_INVOKABLE void scaleStl(const QString &id, double x, double y, double z);
  // What an STL's numbers can mean, as {id, label, metres}. OpenFOAM reads them as metres.
  Q_INVOKABLE QVariantList stlUnits() const;
  // Scales a newly imported STL from that unit into metres
  Q_INVOKABLE void setStlUnit(const QString &id, const QString &unit);
  Q_INVOKABLE void translateStl(const QString &id, double x, double y, double z);
  /** Around axis 0, 1, or 2, through the STL's centre or through the origin. */
  Q_INVOKABLE void rotateStl(const QString &id, int axis, double degrees, bool aboutOrigin);
  /** Splits an STL into solids with surfacePatch, where its faces meet at more than
   *  this many degrees, and reports them through stlSplit. */
  Q_INVOKABLE void splitStl(const QString &id, double featureAngle);
  /** Runs surfaceCheck on one STL and reports through stlChecked. */
  Q_INVOKABLE void checkStl(const QString &id);
  /** Converts the project's binary STLs to ASCII with surfaceConvert, one at a time,
   *  as OpenFOAM's tools read ASCII STL reliably: a binary file whose header starts
   *  with "solid" is read as ASCII and fails. The copy given to surfaceConvert is named
   *  .stlb, which OpenFOAM always reads as binary. Runs after each import and when a
   *  project opens; a file it could not convert is not tried again. Not an undo
   *  operation: the file's surface is the same. Returns whether a conversion started. */
  Q_INVOKABLE bool convertBinaryStls();
  /** Runs surfaceClean on one STL: removes duplicate and illegal triangles, then
   *  collapses edges shorter than minLength (m) and triangles of quality below
   *  minQuality (0 to 1, equilateral 1). Reports through stlRepaired. */
  Q_INVOKABLE void cleanStl(const QString &id, double minLength, double minQuality);
  /** Runs surfaceSubset on one STL: keeps the triangles whose centres are in the box
   *  from min to max, or with keepInside false those outside it. Reports through
   *  stlRepaired; refuses to remove every triangle. */
  Q_INVOKABLE void subsetStl(const QString &id, const QVariantList &min, const QVariantList &max, bool keepInside);
  /** Turns the project's CAD items into the STLs meshing reads, on a worker thread: a
   *  part's bodies a solid each, a fluid's walls and ports, in metres; options as the STEP
   *  tessellation (deviation, deviationUnit "%" or "mm", angle in degrees). Each STL joins
   *  the project with its patches (a fluid's walls a wall, each port a patch of its name)
   *  and a fluid's point inside becomes the location in mesh, all one operation of the
   *  undo history. Needs no OpenFOAM. Reports through cadConverted. */
  Q_INVOKABLE void convertCad(const QStringList &ids, const QVariantMap &options);
  /** Cuts an STL or CAD item of the project by a plane through origin (metres) along
   *  normal, keeping the side normal points to, on a worker thread: an STL with
   *  PlaneSplit::splitStl, its cut capped by a patch capName (symmetry type) and its patches
   *  kept; a STEP file exactly, a fluid's cut becoming a port capName. The part joins the
   *  project as <id>_half and the item is suppressed, one operation of the undo history.
   *  The location in mesh, if on the side removed, moves to its mirror image when that is
   *  inside. kind is "stl" or "cad". Reports through geometrySplit. */
  Q_INVOKABLE void splitGeometry(const QString &id, const QString &kind, const QVariantList &origin,
                                 const QVariantList &normal, const QString &capName);
  /** Renames the project's copy of an STL; its bounds and selection go with it.
   *  The caller renames the viewport's actor. */
  Q_INVOKABLE bool renameStl(const QString &id, const QString &newId);

  /** What a patch of this name would be: "wall", "inlet", "outlet", "symmetry", or
   *  "patch". */
  Q_INVOKABLE QString stlPatchType(const QString &name) const;
  /** The type of every patch there is, for colouring them: STL patches as set, the
   *  block's sides by name, and the rest of the mesh's by its boundary file, with
   *  "inlet" and "outlet" from the name where that says "patch". */
  Q_INVOKABLE QVariantMap patchTypes() const;
  // The patches of the mesh in the case, from its boundary file; empty with none
  QStringList meshPatchNames() const;
  /** Names parts of an STL as one patch, saves that in the project, and rewrites the
   *  STL in constant/triSurface. Everything no patch has becomes one more patch, the
   *  rest, so the surface stays closed. Parts in another patch move to this one, and
   *  a name the STL already has as a patch gains them. False, with errorOccurred, if
   *  the name or parts cannot be used. */
  Q_INVOKABLE bool createStlPatch(const QString &id, const QString &name, const QStringList &parts);
  /** Each STL's parts by its id, in the file's order. */
  QVariantMap stlParts() const;
  /** Renames a part of an STL in the project's copy, and in its patches. False, with
   *  errorOccurred, for a name OpenFOAM cannot read or the STL already has, or a
   *  binary STL. */
  Q_INVOKABLE bool renameStlPart(const QString &id, const QString &part, const QString &newName);
  /** Renames a patch of the mesh in the case, in each of its boundary files, and shows
   *  the mesh again; a split mesh's "<region>/<patch>" in that region's mesh (an interface
   *  keeps its name). Its settings follow (meshPatchRenamed). Generating again brings back
   *  the names it is made with. */
  Q_INVOKABLE bool renameMeshPatch(const QString &name, const QString &newName);
  /** A name with a type in it sets that type too; any other keeps the patch's. */
  Q_INVOKABLE bool renameStlPatch(const QString &id, const QString &name, const QString &newName);
  /** type is one of "wall", "inlet", "outlet", "symmetry", or "patch". */
  Q_INVOKABLE void setStlPatchType(const QString &id, const QString &name, const QString &type);
  /** Its parts join the rest. The rest itself cannot be removed while other patches
   *  exist, as the surface would no longer be closed. */
  Q_INVOKABLE void removeStlPatch(const QString &id, const QString &name);

  /** Converts a mesh made elsewhere into the case with the format's converter
   *  (MeshImport), replacing any mesh there. options is a JSON object of the format's
   *  options by key, as a script's object loses its entries on the way here. A file
   *  OpenFOAM cannot read by its path (spaces) is converted from a copy in the case, with
   *  the rest of its set. A conversion that fails or gives no cells leaves the old mesh
   *  in place. An imported mesh blocks generation until it is removed. */
  Q_INVOKABLE void importMesh(const QString &format, const QString &file, double scale, const QString &options = {});
  /** importMesh of an ASCII Fluent mesh, with fluentMeshToFoam. */
  Q_INVOKABLE void importFluentMesh(const QString &file, double scale);
  /** Deletes the case's mesh however it was made, with any step copies and
   *  processor directories. Settings and geometry stay. */
  Q_INVOKABLE void cleanMesh();

  // Each operation goes on the undo history; none without one
  void setHistory(History *history);
  History *history() const { return m_history; }
  // After History undid an operation: what the project's files and settings are now
  void reloadAfterUndo(const QVariantMap &operation);

signals:
  // A mesh patch was renamed (region empty for a mesh of one region), so its settings follow
  void meshPatchRenamed(const QString &region, const QString &from, const QString &to);
  void stlChanged();
  void stlPatchesChanged();
  void stlPartsChanged();
  void domainChanged();
  void autosizePercentChanged();
  void availabilityChanged();
  void checkReportChanged();
  void activeRegionChanged();
  void regionReportChanged();
  void patchMergingChanged();
  void cadBodiesListed(const QString &id, const QVariantList &bodies);
  void cadBodiesAdded(const QString &name);
  void cadBodiesAddedApart(const QStringList &names);
  // What removeCadBodies or combineCadBodies did, in a sentence; empty if it failed
  void cadBodiesEdited(const QString &id, const QString &message);
  // What turnCadUp, or the turn after an import, did; empty if it failed
  void cadTurned(const QString &id, const QString &message);
  void overwriteConfirmationRequired(const QString &file, const QString &change);
  void errorOccurred(const QString &message);
  void meshReady(const QString &caseDirectory);
  void meshCleared();
  /** A snappyHexMesh mesh now stands where the geometry was. */
  void snappyFinished();
  /** A job or an import made the mesh about to be shown, by any method. */
  void meshGenerated();
  /** The file at this path has new contents. */
  void stlEdited(const QString &path);
  void stlChecked(const QString &id, const QVariantMap &report);
  /** The solids it now has; empty if no edge was sharp enough to split it. */
  void stlSplit(const QString &id, const QStringList &solids);
  /** surfaceClean ("clean") or surfaceSubset ("subset") finished; the STL was
   *  replaced unless the triangle count is the same. */
  void stlRepaired(const QString &id, const QString &tool, int trianglesBefore, int trianglesAfter);
  /** convertCad finished: the STLs it added, absolute, which the view loads; empty if
   *  it failed, which errorOccurred reports */
  void cadConverted(const QStringList &paths);
  /** splitGeometry finished: the new item's id and, for an STL, its file, which the view
   *  loads; empty if it failed, which errorOccurred reports */
  void geometrySplit(const QString &id, const QString &stlPath);
  void snappyChanged();
  void geometryColorsChanged();
  void snappySurfacesChanged();
  void snappyPatchesChanged();
  void cfMeshChanged();
  void meshingMethodChanged();
  void renumberMeshChanged();
  void meshImportFormatsChanged();
  void meshingBlockedReasonChanged();
  void stepLabelChanged();
  void readinessChanged();
  /** The result of checking an STL's surface, with the sentence to show about it. */
  void stlClosureReported(const QString &id, const QString &message, bool closed);
  /** The .vtm files of the feature edges made by extractFeatureEdges, for the view,
   *  and the case directory they were made in: FMSToVTK names its files from there. */
  void featureEdgesReady(const QString &caseDirectory, const QStringList &vtmFiles);
  void cfMeshPickChanged();
  /** A patch picked for the list at target, a settings path such as "localRefinement". */
  void cfMeshPatchPicked(const QString &target, const QString &patch);

private:
  // removeCadBodies and combineCadBodies
  void editCadBodies(const QString &id, const QVariantList &indices, bool combine);
  // turnCadUp, and the turn of an import made in a program whose up is axis (software)
  void turnCad(const QString &id, const QString &axis, const QString &software);
  // Each of them: the STEP file turned on a worker, then TurnCadOperation with params
  void rotateCad(const QString &id, const CadOrientation::Rotation &rotation, QJsonObject params, const QString &starting,
                 const QString &finished);
  void turnImportedCad(const QString &id);
  // Imports to turn once the job under way ends
  QStringList m_pendingTurns;
  enum class Step { None, BlockMesh, CheckMesh, RenumberMesh, ImportMesh, SurfaceCheck, FeatureExtract, Decompose, SnappyHexMesh, Reconstruct, CfMesh, ImproveMesh, FeatureEdges, FeatureCheck, FeatureView, SplitRegions, MergePatches, CadBodies, CadTurn, StlTransform, StlConvert, StlCheck, StlSplit, StlClean, StlSubset, CadConvert, GeometrySplit };
  // What cfMesh reads from one STL: its file, the name of its surface, and its patches
  struct CfMeshInput {
    QString file;
    QString surface;
    QVector<StlPatch> patches;
  };
  // An STL's closure, kept while the file is unchanged
  struct ClosureEntry {
    qint64 size = 0;
    QDateTime modified;
    StlClosure closure;
  };
  QVector<CfMeshInput> cfMeshInputs() const;
  // Waits for the check if the file has not been checked as it is now
  StlClosure closureOf(const QString &file) const;
  // Without waiting: nothing if not checked yet, and a worker then checks it
  std::optional<StlClosure> knownClosure(const QString &file) const;
  void finishClosureCheck(const QString &file, const ClosureEntry &entry);
  // How thin an STL is (stlThickness), measured on a worker: nothing until it is, then
  // snappyChanged
  std::optional<double> knownThickness(const QString &file) const;
  struct ThicknessEntry {
    qint64 size = 0;
    QDateTime modified;
    double thickness = 0;
  };
  mutable QMap<QString, ThicknessEntry> m_thicknessCache;
  mutable QSet<QString> m_thicknessChecks;
  void reportDueClosures();
  QVariantMap closureReport(const CfMeshInput &input, const StlClosure &closure) const;
  // Why cfMesh cannot mesh; empty if it can. Without wait, an STL not checked yet
  // blocks until a worker has checked it.
  QString cfMeshProblem(bool wait = false) const;
  bool writeCfMeshFiles(bool overwrite);
  // The largest extent of the imported STLs, in metres; 0 if there are none
  double largestStlExtent() const;
  struct Job {
    Step step = Step::None;
    QString program;
    QStringList arguments;
    QString surface; // the patch a surfaceCheck is for
    int processors = 1;
    QString copyTo;    // the step whose copy of the mesh to keep afterwards
    QString showView;  // the view to display afterwards
    bool snappyResult = false; // the mesh is complete afterwards, wherever it is
    bool dropSerial = false;   // the mesh stays decomposed, so the block goes
    QString viewFile;          // the .vtm a FMSToVTK job writes, relative to the case
  };

  // The settings snappyHexMesh is written with: regions of suppressed or gone geometry left out
  SnappySettings meshingSnappy() const;
  SnappySettings meshingSnappy(const CaseModel &model) const;
  // The largest cell and the cell at the surface, each automatic where it is 0
  std::pair<double, double> cfMeshSizes(const CfMeshSettings &settings) const;
  // The dictionary render makes, its settings that follow parameters referring to them
  QByteArray withParameters(const std::function<QByteArray(const CaseModel &)> &render) const;
  // Adds the case's parameter file where a dictionary reads it
  void appendParameterFile(QVector<std::pair<QString, QByteArray>> &dictionaries) const;
  // What would be lost by writing a dictionary over one edited outside STORM, or empty
  QString conflictOf(const QString &path, const QByteArray &contents) const;
  // True to write them; false once the user is asked about those edited outside STORM
  bool confirmReplacing(const QVector<std::pair<QString, QByteArray>> &dictionaries, bool overwrite);
  // Parameters edited in the case by hand are the project's before its settings are read
  void readEditedParameters();
  // Points for geometries' regions that have none yet, from their STLs; regions of
  // geometry that is gone dropped
  void updateGeometryRegions();
  // splitMeshRegions -cellZones -overwrite after the jobs queued so far, for a multi-region mesh
  void appendSplitRegionsJob(int processors);
  struct BoundaryPatch {
    QString name;
    QString type;
    qint64 faces = 0;
  };
  // Each split region's patches, from its boundary file (summed over processor*)
  QMap<QString, QVector<BoundaryPatch>> regionBoundaries(const QString &casePath) const;
  // The merges due on that mesh: the saved ones whose patches it still has, and its small
  // walls while mergeSmallWalls is on
  QVector<PatchMerge> mergesDue(const QString &casePath) const;
  // A patch's role in the setup, or its type in the mesh without one; and whether it is a
  // wall by that (a split's patches have the whole mesh's types until the case is written)
  QString patchKind(const QString &region, const BoundaryPatch &patch) const;
  bool isWallPatch(const QString &region, const BoundaryPatch &patch) const;
  // Whether the setup gives this patch anything but its role (a condition of its own)
  bool patchHasConditions(const QString &region, const QString &patch) const;
  // createPatch for each region of these merges, at the front of the queue; false if
  // a dictionary could not be written
  bool queueMergeJobs(const QVector<PatchMerge> &merges, int processors);
  // The merges due, as an operation of the undo history begun before beforeMerging
  // (which saves a new merge), so undoing takes back both
  bool startPatchMerges(const std::function<void()> &beforeMerging);
  // The fvSchemes and fvSolution createPatch needed in system/<region>/, written for it
  QStringList m_mergeScaffolds;
  // The report from splitMeshRegions' log and the latest snappyHexMesh run's, and
  // splitMeshRegions' cellToRegion fields removed
  void finishSplitRegions(const QString &casePath, const QString &splitLogPath, bool reload = true);
  // Removes the regions' meshes splitMeshRegions wrote (constant/<region>/polyMesh) and
  // its cellToRegion fields
  void removeRegionMeshes();
  // The report of the regions split there, read again from the latest logs
  void reloadRegionReport();
  // A dictionary with no entries: its header, comments, and empty sub-dictionaries only
  static bool isEmptyDictionary(const QString &path);
  // The active region's point, and setting it
  std::array<double, 3> activePoint() const;
  void setActivePoint(const std::array<double, 3> &point);
  // renumberMesh after the jobs queued so far, where the project asks for it, before their
  // checkMesh; it takes over showing the mesh, which is read once it is renumbered
  void appendRenumberJob(int processors);
  Job renumberJob(int processors) const;
  // Whether the case holds a solution: a time directory other than 0, serial or decomposed
  bool hasResults() const;
  void applySelectedBounds();
  void applyCfMeshValue(const QString &path, const QJsonValue &value);
  void onProjectOpened();
  void onJobStateChanged();
  bool writeDictionaries(bool overwrite);
  bool writeSupportingFiles();
  void finishImport();
  void dropSettingsOfGonePatches();
  void movePatchSettings(const QString &from, const QString &to);
  bool writeSnappyFiles(bool overwrite, SnappyStage stage);
  bool canStartSnappy();
  QString stlFile(const QString &id) const;
  bool startStlJob(Step step, const QString &id, const QString &program, const QStringList &arguments);
  void replaceStl(const QString &output, QString *error);
  void finishStlJob(Step step);
  void finishStlRepair(Step step, QString *error);
  struct GeometrySplitJob;
  void finishGeometrySplit(const std::shared_ptr<GeometrySplitJob> &job);
  struct CadConversion;
  void finishCadConversion(const std::shared_ptr<CadConversion> &conversion);
  /** Writes an STL into constant/triSurface under its surface name, with its patches. */
  bool writeTriSurface(const QString &file, const QString &surface, const QVector<StlPatch> &patches, QString *error);
  bool replaceStlPatches(const QString &id, const QVector<StlPatch> &patches);
  /** Why this STL's patch could not have this name, given its other patches; empty
   *  if it can. */
  QString stlPatchNameProblem(const QString &id, const QString &name, const QVector<StlPatch> &others) const;
  /** These patches without empty ones, and with the rest as what they leave. */
  QVector<StlPatch> withRest(const QString &id, const QVector<StlPatch> &patches) const;
  void appendSnappyJobs(bool reconstruct, const QString &copyTo, const QString &view);
  void appendSurfaceJobs();
  bool keepMeshCopy(const QString &step);
  bool restoreMeshCopy(const QString &step);
  void removeMeshCopies(const QStringList &steps);
  void removeProcessorDirectories();
  QString meshCopy(const QString &step) const;
  void announceMesh(const QString &view);
  bool finishJob(const Job &job);
  void startNextJob();
  void finishSnappy();
  void setSnappySettings(const SnappySettings &settings);
  void clearSnappyResults();
  void setReport(const QVariantMap &report);

  // The undo history: a synchronous operation, or one whose jobs end later
  bool recorded(std::unique_ptr<Operation> operation, const std::function<bool()> &action);
  void beginOperation(std::unique_ptr<Operation> operation);
  void endOperation(bool succeeded);
  QString stlTool(Step step, const QStringList &arguments) const;
  bool applyCreateStlPatch(const QString &id, const QString &name, const QStringList &parts);
  bool applyRenameStlPatch(const QString &id, const QString &name, const QString &newName);
  bool applySetStlPatchType(const QString &id, const QString &name, const QString &type);
  bool applyRemoveStlPatch(const QString &id, const QString &name);
  bool applyRenameStlPart(const QString &id, const QString &part, const QString &newName);
  bool applyRenameMeshPatch(const QString &name, const QString &newName);
  bool applyRenameStl(const QString &id, const QString &newId);
  bool applyCleanMesh();
  bool applyMergeSnappySteps();

  ProjectManager *m_project;
  History *m_history = nullptr;
  Operation *m_operation = nullptr;
  // Whether a job of the operation completed, so a later failure leaves something
  bool m_operationChanged = false;
  QString m_stlTool;
  FoamJobRunner *m_runner;
  bool m_cfMeshAvailable = true;
  QVariantMap m_stlBounds;
  QString m_selectedStl;
  QVariantMap m_report;
  QVariantMap m_regionReport;
  int m_activeRegion = -1;
  QString m_snappyLog;
  // Each CAD file's bodies as listed, by its path, size, and time
  QMap<QString, QVariantList> m_cadBodies; // the latest snappyHexMesh run's, which says where each region's point was
  Step m_step = Step::None;
  QString m_jobCase;
  ImportedMesh m_importing;
  // The file an imported dictionary replaced in the case, put back if the import fails
  struct CaseFileBefore {
    QString path;
    bool existed = false;
    QByteArray contents;
    QString hash;
  } m_caseFileBefore;
  void restoreCaseFile();
  // The OpenFOAM in use for the converters and renumberMesh's options (setInstallation);
  // empty when not told
  QString m_installation;
  std::shared_ptr<const IForkAdapter> m_foamAdapter;
  bool m_parametersRead = true;
  QVector<Job> m_jobs;
  QString m_currentSurface;
  // snappyHexMesh's phase from its output: refine, snap, or layers
  QString m_snappyPhase;
  void onJobOutput(const QString &text);
  QMap<QString, QVariantMap> m_surfaceReports;
  QStringList m_meshWarnings;
  bool m_pendingSnappy = false;
  bool m_exampleMeshWaiting = false;
  // An example's imported mesh is checked once converted
  bool m_checkAfterImport = false;
  // An example's names for the converted mesh's patches (patch1 → bore), applied before the check
  QMap<QString, QString> m_importPatchNames;
  void renameImportedPatches();
  // Starts an example's snappyHexMesh once it can: its STLs read, nothing running
  void startExampleMesh();
  bool m_pendingCfMesh = false;
  QString m_cfMeshPickTarget;
  // The .vtm files of the feature edges being extracted, once each has been converted
  QStringList m_featureEdgeFiles;
  mutable QMap<QString, ClosureEntry> m_closureCache;
  // The files workers are checking, and the STLs whose report waits for one
  mutable QThreadPool m_closurePool;
  mutable QSet<QString> m_closureChecks;
  QStringList m_closureReportsDue;
  QString m_pendingStep;
  Job m_currentJob;
  QString m_stlJobId;
  // Binary STLs surfaceConvert failed on, by path and modification time
  QSet<QString> m_unconvertibleStls;
  QString m_shownMeshView = QStringLiteral("current");
  // The CAD conversion running, if any, for the project it was started in
  QThread *m_cadThread = nullptr;
  QString m_cadProject;
  // An STL to select once the view reports its bounds, which autosizes the domain
  QString m_pendingSelection;
  // A converted fluid's location in mesh, to keep off the cell faces of the domain
  // fitted to it
  QVariantList m_pendingLocation;
  void refreshGeometryColors();
  mutable std::optional<QVariantMap> m_shownGeometryColors;
  mutable std::optional<QVariantList> m_shownSnappyPatches;
};

#endif // !MESHWORKFLOW_H
