
#include "VtkViewport.h"

#include "cfdengine/AxisLabels.h"
#include "CadModel.h"
#include "CadScene.h"
#include "SceneObjects.h"
#include "Logger.h"
#include "ReadCounter.h"
#include "cfdengine/PolyMeshFiles.h"
#include "cfdengine/StlFile.h"
#include "cfdengine/VtmReader.h"
#include "VtkResults.h"
#include "MeshSlice.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>
#include <vtkActor.h>
#include <vtkAlgorithm.h>
#include <vtkActorCollection.h>
#include <vtkArrowSource.h>
#include <vtkBoundingBox.h>
#include <vtkCubeSource.h>
#include <vtkPlane.h>
#include <vtkPlaneCollection.h>
#include <vtkClipClosedSurface.h>
#include <vtkCylinderSource.h>
#include <vtkTransform.h>
#include <vtkBillboardTextActor3D.h>
#include <vtkCallbackCommand.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkCellLocator.h>
#include <vtkIntArray.h>
#include <vtkCellPicker.h>
#include <vtkIdList.h>
#include <vtkCellData.h>
#include <vtkCameraOrientationRepresentation.h>
#include <vtkColorTransferFunction.h>
#include <vtkLookupTable.h>
#include <vtkScalarBarActor.h>
#include <vtkCoordinate.h>
#include <vtkActor2D.h>
#include <vtkPolyDataMapper2D.h>
#include <vtkCameraOrientationWidget.h>
#include <vtkConeSource.h>
#include <vtkCommand.h>
#include <vtkCompositeDataSet.h>
#include <vtkDataSet.h>
#include <vtkFeatureEdges.h>
#include <vtkInformation.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkDataArray.h>
#include <vtkIdList.h>
#include <vtkPointData.h>
#include <vtkMath.h>
#include <vtkMinimalStandardRandomSequence.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkNamedColors.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkOpenFOAMReader.h>
#include <vtkOutlineSource.h>
#include <vtkPOpenFOAMReader.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPlaneSource.h>
#include <vtkPolyDataMapper.h>
#include <vtkProp.h>
#include <vtkPropPicker.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderer.h>
#include <vtkSTLReader.h>
#include <vtkSmartPointer.h>
#include <vtkSphereSource.h>
#include <vtkLineSource.h>
#include <vtkTextActor.h>
#include <vtkTextProperty.h>
#include <vtkUnsignedCharArray.h>
#include <vtkWeakPointer.h>

#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QColor>
#include <QDir>
#include <QHoverEvent>
#include <QLocale>
#include <QMap>
#include <QHash>
#include <QMutexLocker>
#include <QSet>
#include <QStringList>
#include <QVector>

// A file being read for the scene, as far as the GUI can tell: the worker starts its
// counter as it starts reading, and names each step after that. Most of a load is the
// reading (26 of 28.5 s for a 532 MB STL, nearly all of a mesh), so reading is the
// first 90%, by the bytes read against the files' size.
struct LoadTask {
  static constexpr double kReadShare = 0.9;

  QString title;
  qint64 totalBytes = 0;

  // On the worker, as it starts reading
  void startReading() {
    std::lock_guard<std::mutex> lock(mutex);
    counter = ReadCounter::forCurrentThread();
  }
  // On the worker: the reading is over, and this is what is being done
  void setStep(const QString &text, double fraction) {
    std::lock_guard<std::mutex> lock(mutex);
    step = text;
    done = fraction;
  }
  // How far (0 to 1, or -1 if not known) and the step's text
  std::pair<double, QString> state() {
    std::lock_guard<std::mutex> lock(mutex);
    if (done >= 0)
      return {done, step};
    if (!counter)
      return {0, QObject::tr("Waiting")};
    const qint64 bytes = counter->bytesRead();
    if (bytes < 0 || totalBytes <= 0)
      return {-1, QObject::tr("Reading")};
    // A reader may read some files twice: the share stays below what follows
    const double read = qMin(1.0, double(bytes) / double(totalBytes));
    return {kReadShare * read * 0.99, QObject::tr("Reading %1 of %2").arg(sizeText(qMin(bytes, totalBytes)), sizeText(totalBytes))};
  }

  static QString sizeText(qint64 bytes) {
    if (bytes >= (qint64(1) << 30))
      return QStringLiteral("%1 GB").arg(double(bytes) / double(qint64(1) << 30), 0, 'f', 1);
    return QStringLiteral("%1 MB").arg(double(bytes) / double(1 << 20), 0, 'f', bytes < (qint64(10) << 20) ? 1 : 0);
  }

private:
  std::mutex mutex;
  std::optional<ReadCounter> counter;
  QString step;
  double done = -1;
};

// What a worker thread makes of a mesh's boundary, ready to be put in the scene
struct LoadedMesh {
  struct Patch {
    QString name;
    vtkSmartPointer<vtkPolyData> surface;
  };
  QString error;
  std::vector<Patch> patches;
  qint64 cells = 0;
  double bounds[6] = {};
};

// What a worker thread makes of an STL file, ready to be put in the scene: nothing in
// it is shared with the scene until then
struct LoadedStl {
  QString error;
  QStringList partNames;
  std::vector<int> cellPart;
  vtkSmartPointer<vtkPolyData> surface;
  vtkSmartPointer<vtkUnsignedCharArray> colors;
  vtkSmartPointer<vtkPolyData> edges;
  vtkSmartPointer<vtkCellLocator> locator;
  vtkIdType points = 0;
  vtkIdType triangles = 0;
  double bounds[6] = {};
};

namespace {

// Reads an STL off the render and GUI threads. Its parts come from the file, as the
// reader labels each solid block and one part can have several, under one name. Each
// triangle gets its own three points, as colours by cell do not show on a lit surface
// here, so parts are coloured by vertex.
std::shared_ptr<LoadedStl> readStlForScene(const QString &filePath, LoadTask &task) {
  auto loaded = std::make_shared<LoadedStl>();
  vtkNew<vtkSTLReader> reader;
  reader->SetFileName(filePath.toStdString().c_str());
  // Labels each cell with the solid it is in
  reader->SetScalarTags(true);
  task.startReading();
  reader->Update();
  task.setStep(QObject::tr("Preparing the view"), LoadTask::kReadShare);
  vtkPolyData *polyData = reader->GetOutput();
  if (reader->GetErrorCode() != 0 || !polyData || polyData->GetNumberOfPoints() == 0) {
    loaded->error = QStringLiteral("could not read ") + filePath;
    return loaded;
  }
  loaded->points = polyData->GetNumberOfPoints();
  loaded->triangles = polyData->GetNumberOfCells();
  polyData->GetBounds(loaded->bounds);

  QVector<int> partOfBlock;
  for (const QString &name : stlBlockNames(filePath)) {
    if (!loaded->partNames.contains(name))
      loaded->partNames << name;
    partOfBlock << loaded->partNames.indexOf(name);
  }
  if (loaded->partNames.isEmpty())
    loaded->partNames << kUnnamedStlPart;
  vtkDataArray *labels = polyData->GetCellData()->GetScalars();

  vtkNew<vtkPoints> points;
  vtkNew<vtkCellArray> triangles;
  const vtkIdType cells = polyData->GetNumberOfCells();
  loaded->cellPart.resize(cells);
  points->Allocate(cells * 3);
  vtkNew<vtkIdList> corners;
  for (vtkIdType cell = 0; cell < cells; ++cell) {
    const int block = labels ? static_cast<int>(labels->GetTuple1(cell)) : 0;
    loaded->cellPart[cell] = block < partOfBlock.size() ? partOfBlock[block] : 0;
    polyData->GetCellPoints(cell, corners);
    triangles->InsertNextCell(corners->GetNumberOfIds());
    for (vtkIdType corner = 0; corner < corners->GetNumberOfIds(); ++corner)
      triangles->InsertCellPoint(points->InsertNextPoint(polyData->GetPoint(corners->GetId(corner))));
  }
  loaded->colors = vtkSmartPointer<vtkUnsignedCharArray>::New();
  // With alpha, so a part can be ghosted or hidden alone (X-ray, isolation)
  loaded->colors->SetNumberOfComponents(4);
  loaded->colors->SetNumberOfTuples(points->GetNumberOfPoints());
  loaded->surface = vtkSmartPointer<vtkPolyData>::New();
  loaded->surface->SetPoints(points);
  loaded->surface->SetPolys(triangles);
  loaded->surface->GetPointData()->SetScalars(loaded->colors);

  task.setStep(QObject::tr("Finding sharp edges"), 0.93);
  vtkNew<vtkFeatureEdges> sharp;
  sharp->SetInputData(polyData);
  sharp->SetFeatureAngle(30);
  sharp->FeatureEdgesOn();
  sharp->BoundaryEdgesOn();
  sharp->NonManifoldEdgesOn();
  sharp->ManifoldEdgesOff();
  sharp->ColoringOff();
  sharp->Update();
  loaded->edges = vtkSmartPointer<vtkPolyData>::New();
  loaded->edges->ShallowCopy(sharp->GetOutput());

  task.setStep(QObject::tr("Preparing for picking"), 0.97);
  loaded->locator = vtkSmartPointer<vtkCellLocator>::New();
  loaded->locator->SetDataSet(loaded->surface);
  loaded->locator->BuildLocator();
  return loaded;
}

// Reads a mesh's boundary off the render and GUI threads: not the cells inside, nor
// zones or fields, which nothing here shows. The cell count comes from owner instead.
std::shared_ptr<LoadedMesh> readMeshForScene(const QString &caseDirectory, LoadTask &task) {
  auto loaded = std::make_shared<LoadedMesh>();
  const QDir directory(caseDirectory);
  const QString marker = directory.filePath(QStringLiteral("case.foam"));
  if (!QFile::exists(marker)) {
    loaded->error = QStringLiteral("Cannot display the mesh: missing ") + marker;
    return loaded;
  }
  const bool decomposed = !directory.exists(QStringLiteral("constant/polyMesh/boundary")) &&
                          directory.exists(QStringLiteral("processor0/constant/polyMesh/boundary"));
  vtkSmartPointer<vtkOpenFOAMReader> reader;
  if (decomposed) {
    // Reads every processor directory when it has no other processes to share with
    auto parallelReader = vtkSmartPointer<vtkPOpenFOAMReader>::New();
    parallelReader->SetCaseType(vtkPOpenFOAMReader::DECOMPOSED_CASE);
    reader = parallelReader;
  } else {
    reader = vtkSmartPointer<vtkOpenFOAMReader>::New();
  }
  task.startReading();
  reader->SetFileName(QFile::encodeName(marker).constData());
  reader->SetCreateCellToPoint(0);
  reader->SetReadZones(0);
  reader->UpdateInformation();
  // A case split into regions (constant/<region>/polyMesh) is shown region by region, its
  // patches named <region>/<patch>: the whole mesh in constant/polyMesh is the same cells
  bool regions = false;
  for (int i = 0; i < reader->GetNumberOfPatchArrays(); ++i)
    regions = regions || QLatin1String(reader->GetPatchArrayName(i)).startsWith(QLatin1Char('/'));
  if (regions) {
    reader->DisableAllPatchArrays();
    for (int i = 0; i < reader->GetNumberOfPatchArrays(); ++i) {
      const QString array = QString::fromUtf8(reader->GetPatchArrayName(i));
      if (array.startsWith(QLatin1Char('/')) && array.section(QLatin1Char('/'), 2, 2) == QLatin1String("patch"))
        reader->SetPatchArrayStatus(reader->GetPatchArrayName(i), 1);
    }
  } else {
    reader->EnableAllPatchArrays();
    reader->SetPatchArrayStatus("internalMesh", 0);
  }
  reader->DisableAllCellArrays();
  reader->DisableAllPointArrays();
  reader->DisableAllLagrangianArrays();
  reader->Update();
  task.setStep(QObject::tr("Preparing the view"), LoadTask::kReadShare);

  vtkMultiBlockDataSet *output = reader->GetOutput();
  // Each boundary block: the mesh's, or each region's within its own block
  std::vector<std::pair<QString, vtkMultiBlockDataSet *>> boundaries;
  for (unsigned int i = 0; output && i < output->GetNumberOfBlocks(); ++i) {
    const char *name = output->GetMetaData(i)->Get(vtkCompositeDataSet::NAME());
    if (!name)
      continue;
    if (QLatin1String(name) == QLatin1String("boundary")) {
      boundaries.push_back({QString(), vtkMultiBlockDataSet::SafeDownCast(output->GetBlock(i))});
      continue;
    }
    auto *region = vtkMultiBlockDataSet::SafeDownCast(output->GetBlock(i));
    if (!regions || !region || QLatin1String(name) == QLatin1String("defaultRegion"))
      continue;
    for (unsigned int j = 0; j < region->GetNumberOfBlocks(); ++j) {
      const char *inner = region->GetMetaData(j)->Get(vtkCompositeDataSet::NAME());
      if (inner && QLatin1String(inner) == QLatin1String("boundary"))
        boundaries.push_back({QString::fromUtf8(name), vtkMultiBlockDataSet::SafeDownCast(region->GetBlock(j))});
    }
  }
  for (const auto &[regionName, boundary] : boundaries) {
    for (unsigned int j = 0; boundary && j < boundary->GetNumberOfBlocks(); ++j) {
      auto *polyData = vtkPolyData::SafeDownCast(boundary->GetBlock(j));
      const char *patchName = boundary->GetMetaData(j)->Get(vtkCompositeDataSet::NAME());
      // Faces between processes are not a boundary of the mesh
      if (!polyData || !patchName || polyData->GetNumberOfCells() == 0 ||
          QLatin1String(patchName).startsWith(QLatin1String("procBoundary")))
        continue;
      const QString patch = QString::fromUtf8(patchName);
      double b[6];
      polyData->GetBounds(b);
      const bool first = loaded->patches.empty();
      for (int axis = 0; axis < 3; ++axis) {
        loaded->bounds[2 * axis] = first ? b[2 * axis] : std::min(loaded->bounds[2 * axis], b[2 * axis]);
        loaded->bounds[2 * axis + 1] = first ? b[2 * axis + 1] : std::max(loaded->bounds[2 * axis + 1], b[2 * axis + 1]);
      }
      loaded->patches.push_back({regionName.isEmpty() ? patch : regionName + QLatin1Char('/') + patch, polyData});
    }
  }
  if (loaded->patches.empty()) {
    loaded->error = QStringLiteral("Cannot display the mesh: no boundary patches found in ") + marker;
    return loaded;
  }
  task.setStep(QObject::tr("Counting cells"), 0.95);
  loaded->cells = PolyMeshFiles::caseCells(caseDirectory);
  return loaded;
}

struct ActorEntry {
  vtkSmartPointer<vtkActor> actor;
  // Its sharp edges and the rims of its parts
  vtkSmartPointer<vtkActor> edges;
  bool visible = true;
  double opacity = 1;
  // What an STL is made of, and which part each triangle is in. Each triangle has its
  // own three points in surface, in the same order as its colours.
  QStringList partNames;
  std::vector<int> cellPart;
  vtkSmartPointer<vtkPolyData> surface;
  vtkSmartPointer<vtkUnsignedCharArray> colors;
  // Over surface, for picking points and parts without testing every triangle
  vtkSmartPointer<vtkCellLocator> locator;
};

struct MyVtkData : vtkObject {
  static MyVtkData *New();
  vtkTypeMacro(MyVtkData, vtkObject);

  vtkSmartPointer<vtkRenderer> renderer;
  // Behind the scene, with a camera of its own that follows the scene's, so the grid
  // neither counts towards fitting the view nor is clipped to what the scene spans
  vtkSmartPointer<vtkRenderer> backdrop;
  // In front of the scene: the location in mesh's ball, arrows, and labels, drawn after the
  // scene with its depth cleared, so no geometry or mesh hides them. Its camera follows the
  // scene's, with a clipping range of its own.
  vtkSmartPointer<vtkRenderer> overlay;
  vtkSmartPointer<vtkActor> grid;
  vtkSmartPointer<vtkActor> axes;
  double gridStep = 0;
  double gridHalf = 0;

  QString mouseMode = QStringLiteral("rotate");

  bool geometryVisible = true;
  QString geometryStyle = QStringLiteral("shaded");
  bool geometryFaded = false;
  // Every STL hidden, whatever else says (setGeometryHidden)
  bool geometryHidden = false;
  bool meshVisible = true;
  QString meshStyle = QStringLiteral("transparent");
  double seeThroughOpacity = 0.25;
  QSet<QString> hiddenPatches;
  // Interfaces whose eye was turned on: drawn instead of their twin, the other region's side
  QSet<QString> preferredInterfaces;

  bool partSelection = false;
  QString selectedStl;
  QSet<QString> selectedParts;
  QVariantMap partGroups;
  QVariantMap patchTypes;
  // By region name, the colour of its mesh's patches
  QVariantMap regionColors;
  // Each geometry's colour by its id (MeshWorkflow::geometryColors), and the one whose
  // location is placed, which fades less than the others
  QVariantMap geometryColors;
  QString geometryFocus;
  // The frame counter's (VtkViewport::statsText)
  std::shared_ptr<VtkViewport::FrameStats> frameStats;
  std::chrono::steady_clock::time_point renderStarted;
  QStringList regionOrder;

  QMap<QString, ActorEntry> actors;
  QMap<vtkActor *, QString> actorToId;
  // Visibility and opacity asked for an STL still being read: {id: {visible, opacity}}
  QHash<QString, std::pair<bool, double>> laterDisplay;
  QMap<QString, vtkSmartPointer<vtkActor>> meshPatches;
  // The surfaces and feature edges shown by showFeatureEdges
  std::vector<vtkSmartPointer<vtkActor>> featureEdgeActors;
  std::vector<vtkSmartPointer<vtkProp>> previewProps;
  // The arrows that move each side, in the order xMin, xMax, yMin, yMax, zMin, zMax
  std::array<vtkSmartPointer<vtkActor>, 6> previewHandles;
  int draggedSide = -1;
  std::vector<vtkSmartPointer<vtkProp>> snappyMarkers;
  // The arrows that move the location in mesh along x, y, and z
  std::array<vtkSmartPointer<vtkActor>, 3> locationHandles;
  int draggedLocationAxis = -1;
  bool locationArrowsVisible = true;
  vtkSmartPointer<vtkActor> locationSphere;
  bool locationSphereVisible = true;
  bool previewVisible = false;
  // While set, a click picks a point on this STL instead of selecting its parts: the
  // pickDepth-th surface along the click, 1 being the nearest
  QString pointPickStl;
  int pickDepth = 1;
  std::vector<vtkSmartPointer<vtkActor>> pickMarkers;
  // Results of a run (showResults): the coloured surfaces and the legend; the mesh's
  // patches are hidden while they show
  std::vector<vtkSmartPointer<vtkProp>> resultProps;
  // Meshing's plane through the mesh's cells (VtkViewport::showMeshSlice)
  vtkSmartPointer<vtkActor> meshSlice;
  bool showingResults = false;
  // setFields regions (setRegionMarkers): their shapes, and the active one's arrows, each
  // from origin along direction, length long
  struct RegionHandle {
    vtkSmartPointer<vtkActor> actor;
    double origin[3];
    double direction[3];
    double length;
    QString role;
    // The streamlines' seed source's (setSeedSourceMarker), its index among them
    bool seed = false;
    int index = 0;
  };
  std::vector<vtkSmartPointer<vtkActor>> regionMarkers;
  std::vector<RegionHandle> regionHandles;
  int draggedRegionHandle = -1;
  // The STLs regions show, read on a worker, by path, size, and time
  QHash<QString, vtkSmartPointer<vtkPolyData>> regionStls;
  // The mesh faint while regions show (setMeshFaded)
  bool meshFaded = false;
  // setHighlightedPatch's: the region and patch the Boundary Conditions tab edits
  QString highlightRegion;
  QString highlightPatch;

  // CAD layers (setCadScene), each a controller's: their actors, by the key clicks report
  struct CadLayer {
    std::vector<vtkSmartPointer<vtkActor>> actors;
    QMap<vtkActor *, QString> keys;
    // Each item's surface and edges, as the style draws them
    struct Surface {
      vtkSmartPointer<vtkActor> actor;
      vtkSmartPointer<vtkActor> edges;
      double opacity = 1;
      bool styled = false;
      // A project CAD item (CadScene::Item::object): its id, its bodies' surfaces, those
      // their eyes hide, and its colour; what is drawn is a copy of its surface and edges
      // with a colour per triangle and line, the bodies hidden or ghosted see-through
      QString object;
      std::vector<vtkSmartPointer<vtkPolyData>> bodies;
      std::vector<bool> bodyHidden;
      std::array<double, 3> color{0.74, 0.75, 0.79};
      double scale = 1;
      vtkSmartPointer<vtkPolyData> drawn;
      vtkSmartPointer<vtkPolyData> drawnEdges;
      // Over drawn, in the CAD's units, built on the first click
      vtkSmartPointer<vtkCellLocator> locator;
    };
    std::vector<Surface> surfaces;
    bool visible = true;
  };
  QMap<QString, CadLayer> cadLayers;
  // While set, a click picks in this layer instead of selecting STL parts
  QString cadPickLayer;
  // The arrows of the layers' handles, dragged along their direction
  struct CadHandle {
    vtkSmartPointer<vtkActor> actor;
    QString layer;
    double origin[3];
    double direction[3];
    double length;
    QString role;
  };
  std::vector<CadHandle> cadHandles;
  int draggedCadHandle = -1;

  // Inspection (VtkViewport::selectedObjects, xray, isolatedObjects): what is selected, how
  // things are drawn for a while, the objects under the last click, and what is drawn on top
  // of the scene for the selection
  QStringList selectedObjects;
  SceneObjects::Inspection inspection;
  // Parts of each STL their eyes hide, by the STL's id; kept while it is read again
  QHash<QString, QSet<QString>> hiddenParts;
  SceneObjects::PickCycle pickCycle;
  // Over each mesh patch, for clicks, built on the first one that reaches it
  QHash<QString, vtkSmartPointer<vtkCellLocator>> patchLocators;
  // Tells the GUI thread of the selection, the click's candidates, and what is isolated
  std::function<void(const QStringList &, int, int, const QStringList &)> reportObjects;

  // The light theme's view: light background, dark grid, text, and preview lines
  bool lightTheme = false;
  // What of the block preview follows the theme
  std::vector<vtkSmartPointer<vtkBillboardTextActor3D>> previewLabels;
  vtkSmartPointer<vtkActor> previewEdges;
  vtkSmartPointer<vtkActor> previewDivisions;
};

vtkStandardNewMacro(MyVtkData);

// The selection's colour, apart from every other the view uses (Style.objectSelectionColor):
// what is selected is painted solid in it. The patch Boundary Conditions edits is lime, and
// regions and geometries have colours of their own.
const double kSelectionColor[3] = {0.0, 229 / 255.0, 1.0};
const unsigned char kSelectionTint[3] = {0, 229, 255};

// The selection, and the parts the Geometry tab has selected
QStringList effectiveSelection(const MyVtkData *vtk) {
  QStringList keys = vtk->selectedObjects;
  for (const QString &part : vtk->selectedParts)
    keys << SceneObjects::partKey(vtk->selectedStl, part);
  return keys;
}

// Whether an STL's part is shown by the eyes: the STL's, the geometry's, and its own
bool partShown(const MyVtkData *vtk, const QString &id, const ActorEntry &entry, const QString &part) {
  return entry.visible && vtk->geometryVisible && !vtk->geometryHidden && !vtk->hiddenParts.value(id).contains(part);
}

SceneObjects::Look lookOf(const MyVtkData *vtk, const QString &leaf, bool ownVisible) {
  return vtk->inspection.look(leaf, ownVisible, effectiveSelection(vtk));
}

unsigned char alphaOf(const MyVtkData *vtk, SceneObjects::Look look) {
  switch (look) {
  case SceneObjects::Look::Hidden:
    return 0;
  case SceneObjects::Look::Ghost:
    return static_cast<unsigned char>(std::clamp(vtk->inspection.ghostOpacity, 0.0, 1.0) * 255);
  case SceneObjects::Look::Normal:
    break;
  }
  return 255;
}

// Defined further down; the interactor uses them
void applyInspection(MyVtkData *vtk);
void updateEmphasis(MyVtkData *vtk);
// Drops what the scene no longer has from the selection and isolation, and reports it
void pruneObjects(MyVtkData *vtk);
// Tells the GUI thread of the selection and isolation
void tellObjects(MyVtkData *vtk);
struct ObjectHit {
  QString key;
  double distance;
};
// The objects under a click, nearest first, each once; an STL's parts apart when partsApart,
// else an STL of one part as itself
std::vector<ObjectHit> objectsUnder(MyVtkData *vtk, vtkRenderer *renderer, const int *position, bool partsApart);

// The view's colours in each theme, as Style.qml's view colours are
struct ViewPalette {
  double top[3];
  double bottom[3];
  unsigned char grid[3];
  double gridAlpha;
  double text[3];
  double edges[3];
  double divisions[3];
};

const ViewPalette &viewPalette(const MyVtkData *vtk) {
  static const ViewPalette dark{{0.165, 0.188, 0.227}, {0.165, 0.188, 0.227}, {255, 255, 255}, 60,
                                {0.9, 0.9, 0.9},       {1, 1, 1},             {0.8, 0.82, 0.86}};
  static const ViewPalette light{{0.965, 0.969, 0.976}, {0.84, 0.855, 0.878}, {64, 74, 90}, 70,
                                 {0.13, 0.15, 0.19},    {0.2, 0.23, 0.28},    {0.35, 0.39, 0.45}};
  return vtk->lightTheme ? light : dark;
}

void removeResultProps(MyVtkData *vtk) {
  for (const auto &prop : vtk->resultProps)
    vtk->renderer->RemoveViewProp(prop);
  vtk->resultProps.clear();
}

// Each cell's main phase, as VtkResults marks it (its kMainPhase)
const char *const kMainPhaseArray = "storm_phase";

// A legend of categories (each phase): a swatch and a name each, in a column or a row, from
// the box's top corner on the side away from the view's edge (`alignRight` for the right
// side). VTK's scalar bar puts annotations opposite its labels, over the bar at the view's
// right edge, so these are drawn as 2-D props of their own.
std::vector<vtkSmartPointer<vtkProp>> categoryLegend(const QString &title, const QStringList &names,
                                                     const QList<QColor> &colours, double x, double y, double boxWidth,
                                                     double boxHeight, bool vertical, bool alignRight,
                                                     const double text[3]) {
  std::vector<vtkSmartPointer<vtkProp>> props;
  const auto label = [&](const QString &input, int size, bool bold, double px, double py, bool right) {
    auto actor = vtkSmartPointer<vtkTextActor>::New();
    actor->SetInput(input.toUtf8().constData());
    vtkTextProperty *property = actor->GetTextProperty();
    property->SetFontSize(size);
    property->SetBold(bold);
    property->SetShadow(false);
    property->SetColor(text[0], text[1], text[2]);
    property->SetVerticalJustificationToCentered();
    if (right)
      property->SetJustificationToRight();
    actor->SetDisplayPosition(int(px), int(py));
    props.push_back(actor);
  };
  const double swatch = 14, row = 22, top = y + boxHeight;
  const double edge = alignRight ? x + boxWidth : x;
  label(title, 13, true, edge, top - 8, alignRight);
  vtkNew<vtkPoints> points;
  vtkNew<vtkCellArray> quads;
  vtkNew<vtkUnsignedCharArray> rgb;
  rgb->SetNumberOfComponents(3);
  double across = x;
  for (int i = 0; i < names.size(); ++i) {
    // Its swatch's lower left corner
    double sx, sy;
    if (vertical) {
      sx = alignRight ? edge - swatch : edge;
      sy = top - 30 - (i + 1) * row + (row - swatch) / 2;
    } else {
      sx = across;
      sy = top - 30 - row + (row - swatch) / 2;
      across += swatch + 8 + 8 * names.at(i).size() + 16;
    }
    const vtkIdType first = points->GetNumberOfPoints();
    points->InsertNextPoint(sx, sy, 0);
    points->InsertNextPoint(sx + swatch, sy, 0);
    points->InsertNextPoint(sx + swatch, sy + swatch, 0);
    points->InsertNextPoint(sx, sy + swatch, 0);
    const vtkIdType ids[4] = {first, first + 1, first + 2, first + 3};
    quads->InsertNextCell(4, ids);
    const QColor colour = colours.value(i, QColor(Qt::gray));
    rgb->InsertNextTuple3(colour.red(), colour.green(), colour.blue());
    const bool nameLeft = vertical && alignRight;
    label(names.at(i), 12, false, nameLeft ? sx - 8 : sx + swatch + 8, sy + swatch / 2, nameLeft);
  }
  vtkNew<vtkPolyData> swatches;
  swatches->SetPoints(points);
  swatches->SetPolys(quads);
  swatches->GetCellData()->SetScalars(rgb);
  vtkNew<vtkCoordinate> display;
  display->SetCoordinateSystemToDisplay();
  vtkNew<vtkPolyDataMapper2D> mapper;
  mapper->SetInputData(swatches);
  mapper->SetTransformCoordinate(display);
  mapper->SetScalarModeToUseCellData();
  mapper->SetColorModeToDirectScalars();
  auto actor = vtkSmartPointer<vtkActor2D>::New();
  actor->SetMapper(mapper);
  props.push_back(actor);
  return props;
}

// How results are coloured and their legends laid out (VtkViewport::setResultsStyle):
// display only, so a change redraws the scene shown without reading the case again
struct ResultsStyle {
  // "rainbow" (blue, cyan, green, yellow, red, as Fluent and CFX draw contours) or
  // "coolToWarm" (ParaView's)
  QString colourMap = QStringLiteral("rainbow");
  // Bands of colour, each a level between two labels; smooth has none
  int levels = 16;
  bool smooth = false;
  QString orientation = QStringLiteral("vertical");
  // "left", "right", "bottom", or "top" of the view
  QString location = QStringLiteral("left");
  // "scientific" (3.551e+01) or "fixed" (digits enough for the labels to differ)
  QString format = QStringLiteral("scientific");
  // The colour of what is coloured solid
  double solid[3] = {0.78, 0.80, 0.84};
  // Pixels of the view's left side behind the panels, kept clear of a legend there
  double leftInset = 0;
  // A field's name and unit for its legend: {name: {label, unit}}
  QVariantMap titles;
  // Phase fractions drawn in their phases' colours: {field: [low, high]} (#rrggbb)
  QVariantMap phaseColours;
  // The cells' edges on the patches and the plane: the mesh at that time, its refinement
  bool meshEdges = false;

  static ResultsStyle from(const QVariantMap &map) {
    ResultsStyle style;
    style.colourMap = map.value(QStringLiteral("colourMap"), style.colourMap).toString();
    style.levels = qBound(2, map.value(QStringLiteral("levels"), style.levels).toInt(), 64);
    style.smooth = map.value(QStringLiteral("smooth"), false).toBool();
    style.orientation = map.value(QStringLiteral("orientation"), style.orientation).toString();
    style.location = map.value(QStringLiteral("location"), style.location).toString();
    style.format = map.value(QStringLiteral("format"), style.format).toString();
    const QColor solid(map.value(QStringLiteral("solidColour")).toString());
    if (solid.isValid())
      style.solid[0] = solid.redF(), style.solid[1] = solid.greenF(), style.solid[2] = solid.blueF();
    style.leftInset = std::max(0.0, map.value(QStringLiteral("leftInset"), 0).toDouble());
    style.titles = map.value(QStringLiteral("titles")).toMap();
    style.phaseColours = map.value(QStringLiteral("phaseColours")).toMap();
    style.meshEdges = map.value(QStringLiteral("meshEdges"), false).toBool();
    return style;
  }
};

// The colour table of a field over its range: a band per level, or smooth
vtkSmartPointer<vtkLookupTable> resultsTable(const ResultsStyle &style, const ResultsColour &colour) {
  // Categories (the phases): one colour each, named in the legend
  if (!colour.categories.isEmpty()) {
    auto table = vtkSmartPointer<vtkLookupTable>::New();
    const int count = int(colour.categories.size());
    // A band for each, centred on its number; categoryLegend names them
    table->SetNumberOfTableValues(count);
    table->SetRange(-0.5, count - 0.5);
    for (int i = 0; i < count; ++i) {
      const QColor shade(colour.categoryColours.value(i));
      const QColor used = shade.isValid() ? shade : QColor::fromHsvF(std::fmod(i * 0.618034, 1.0), 0.6, 0.9);
      table->SetTableValue(i, used.redF(), used.greenF(), used.blueF(), 1);
    }
    return table;
  }
  vtkNew<vtkColorTransferFunction> map;
  const QVariantList phases = style.phaseColours.value(colour.field).toList();
  if (phases.size() == 2 && colour.components == 1 && !colour.solid) {
    // From the other phase's colour to the phase's own
    const QColor low(phases.at(0).toString());
    const QColor high(phases.at(1).toString());
    map->SetColorSpaceToRGB();
    map->AddRGBPoint(0, low.redF(), low.greenF(), low.blueF());
    map->AddRGBPoint(1, high.redF(), high.greenF(), high.blueF());
  } else if (style.colourMap == QLatin1String("coolToWarm")) {
    map->SetColorSpaceToDiverging();
    map->AddRGBPoint(0, 0.231, 0.298, 0.753);
    map->AddRGBPoint(1, 0.706, 0.016, 0.150);
  } else {
    map->SetColorSpaceToRGB();
    map->AddRGBPoint(0.00, 0, 0, 1);
    map->AddRGBPoint(0.25, 0, 1, 1);
    map->AddRGBPoint(0.50, 0, 1, 0);
    map->AddRGBPoint(0.75, 1, 1, 0);
    map->AddRGBPoint(1.00, 1, 0, 0);
  }
  const int count = style.smooth ? 256 : style.levels;
  auto table = vtkSmartPointer<vtkLookupTable>::New();
  table->SetNumberOfTableValues(count);
  table->SetRange(colour.range[0], colour.range[1]);
  for (int i = 0; i < count; ++i) {
    // The first band the map's low end, the last its high end
    const double t = style.smooth ? double(i) / (count - 1) : (count > 1 ? double(i) / (count - 1) : 0.5);
    double rgb[3];
    map->GetColor(t, rgb);
    table->SetTableValue(i, rgb[0], rgb[1], rgb[2], 1);
  }
  if (colour.component < 0)
    table->SetVectorModeToMagnitude();
  else
    table->SetVectorModeToComponent(), table->SetVectorComponent(colour.component);
  return table;
}

// Scientific labels as Fluent writes them (3.551e+01), with more digits where the values
// are close together for their size (p of 99999.98 to 100000.6), so neighbours differ
QString scientificFormat(double largest, double step) {
  int digits = 3;
  if (largest > 0 && step > 0)
    digits = qBound(3, int(std::ceil(std::log10(largest / step))), 9);
  return QStringLiteral("%.%1e").arg(digits);
}

// Labels for a legend: at the bands' edges, as many as fit in its length (in pixels, a
// label taking about `each`), the levels shared out evenly
int legendLabels(const ResultsStyle &style, double length, double each) {
  const int fit = std::max(2, int(length / each));
  if (style.smooth)
    return std::min(fit, 11);
  for (int divisions = std::min(style.levels, fit - 1); divisions >= 1; --divisions) {
    if (style.levels % divisions == 0)
      return divisions + 1;
  }
  return 2;
}

const unsigned char kAxisTints[3][3] = {{224, 108, 117}, {152, 195, 121}, {97, 175, 239}};

void setHandleActive(MyVtkData *vtk, int side, bool active) {
  if (auto &handle = vtk->previewHandles[side]) {
    const unsigned char *tint = kAxisTints[side / 2];
    if (active)
      handle->GetProperty()->SetColor(1, 1, 1);
    else
      handle->GetProperty()->SetColor(tint[0] / 255.0, tint[1] / 255.0, tint[2] / 255.0);
  }
}

void setLocationHandleActive(MyVtkData *vtk, int axis, bool active) {
  if (auto &handle = vtk->locationHandles[axis]) {
    const unsigned char *tint = kAxisTints[axis];
    if (active)
      handle->GetProperty()->SetColor(1, 1, 1);
    else
      handle->GetProperty()->SetColor(tint[0] / 255.0, tint[1] / 255.0, tint[2] / 255.0);
  }
}

// A region's arrow: white while dragged, else by what it does: moving along an axis in
// that axis's tint, resizing orange, the outside point yellow
void setRegionHandleActive(MyVtkData *vtk, int index, bool active) {
  if (index < 0 || index >= int(vtk->regionHandles.size()))
    return;
  const auto &handle = vtk->regionHandles[index];
  vtkProperty *property = handle.actor->GetProperty();
  if (active) {
    property->SetColor(1, 1, 1);
    return;
  }
  if (handle.role == QLatin1String("resize")) {
    property->SetColor(1.0, 0.6, 0.2);
    return;
  }
  if (handle.role == QLatin1String("point")) {
    property->SetColor(0.95, 0.85, 0.25);
    return;
  }
  for (int axis = 0; axis < 3; ++axis) {
    if (std::abs(handle.direction[axis]) > 0.99) {
      const unsigned char *tint = kAxisTints[axis];
      property->SetColor(tint[0] / 255.0, tint[1] / 255.0, tint[2] / 255.0);
      return;
    }
  }
  property->SetColor(1.0, 0.6, 0.2);
}

// A CAD handle: white while dragged, else by what it does: moving light blue, the length
// blue, the size yellow
void setCadHandleActive(MyVtkData *vtk, int index, bool active) {
  if (index < 0 || index >= int(vtk->cadHandles.size()))
    return;
  const auto &handle = vtk->cadHandles[size_t(index)];
  vtkProperty *property = handle.actor->GetProperty();
  if (active)
    property->SetColor(1, 1, 1);
  else if (handle.role == QLatin1String("length"))
    property->SetColor(0.25, 0.45, 1.0);
  else if (handle.role == QLatin1String("size"))
    property->SetColor(0.98, 0.85, 0.2);
  else if (handle.role == QLatin1String("rotate"))
    property->SetColor(1.0, 0.5, 0.15);
  else
    property->SetColor(0.65, 0.85, 1.0);
}

// The same in every tab: red in, green out, grey walls. Style.qml has these too.
const unsigned char *patchTypeColor(const QString &type) {
  static const QHash<QString, std::array<unsigned char, 3>> kTypeColors = {
      {QStringLiteral("inlet"), {226, 87, 76}},     {QStringLiteral("outlet"), {76, 175, 80}},
      {QStringLiteral("wall"), {150, 156, 166}},    {QStringLiteral("symmetry"), {149, 117, 205}},
      {QStringLiteral("patch"), {108, 155, 210}},    {QStringLiteral("empty"), {90, 96, 106}}};
  const auto it = kTypeColors.constFind(type);
  return it == kTypeColors.cend() ? nullptr : it->data();
}

// Selected surfaces glow, unlike any patch type
const unsigned char kSelectedColor[3] = {204, 255, 0};

// A patch's parts in its type's colour, parts in no patch in colours of their own, and
// the selected parts picked out. One part alone stays the actor's colour until selected.
// With geometries apart by colour, a geometry's walls and parts in no patch take shades of
// its colour, and all of it while faded (placing a location, where only which is which
// matters)
void paintParts(MyVtkData *vtk, const QString &id, const ActorEntry &entry) {
  if (!entry.colors)
    return;
  using Rgb = std::array<unsigned char, 3>;
  const auto rgb = [](const unsigned char *c) { return Rgb{c[0], c[1], c[2]}; };
  // None of them red, green, or grey, which are patch types
  static const Rgb kColors[] = {{97, 175, 239}, {229, 192, 123}, {198, 120, 221}, {86, 182, 194}, {209, 154, 102}};
  const QColor geometry(vtk->geometryColors.value(id).toString());
  const bool tinted = geometry.isValid();
  const bool tintAll = tinted && vtk->geometryFaded;
  std::vector<Rgb> shades;
  if (tinted) {
    for (const double factor : {1.0, 0.78, 1.18, 0.62, 0.9}) {
      const auto scaled = [factor](int c) { return static_cast<unsigned char>(std::clamp(c * factor, 0.0, 255.0)); };
      shades.push_back({scaled(geometry.red()), scaled(geometry.green()), scaled(geometry.blue())});
    }
  }
  QHash<QString, Rgb> colorOfPart;
  for (const QVariant &group : vtk->partGroups.value(id).toList()) {
    const QVariantMap patch = group.toMap();
    const QString type = patch.value(QStringLiteral("type")).toString();
    const unsigned char *color = patchTypeColor(type);
    Rgb chosen = color ? rgb(color) : kColors[0];
    if (tinted && (tintAll || !color || type == QLatin1String("wall")))
      chosen = shades[0];
    for (const QVariant &part : patch.value(QStringLiteral("parts")).toList())
      colorOfPart[part.toString()] = chosen;
  }
  std::vector<Rgb> colorOf(entry.partNames.size());
  std::vector<unsigned char> alphaOfPart(entry.partNames.size(), 255);
  const QStringList selection = effectiveSelection(vtk);
  bool anySelected = false;
  const bool ownVisible = entry.visible && vtk->geometryVisible && !vtk->geometryHidden;
  bool seeThrough = false;
  int nextColor = 0;
  for (int part = 0; part < entry.partNames.size(); ++part) {
    const QString &name = entry.partNames[part];
    Rgb color;
    if (colorOfPart.contains(name))
      color = colorOfPart[name];
    else if (tinted)
      color = shades[tintAll ? 0 : nextColor++ % 5];
    else
      color = kColors[nextColor++ % 5];
    const bool selected = SceneObjects::coveredBy(selection, SceneObjects::partKey(id, name));
    anySelected = anySelected || selected;
    colorOf[part] = selected ? Rgb{kSelectionTint[0], kSelectionTint[1], kSelectionTint[2]} : color;
    alphaOfPart[size_t(part)] = alphaOf(vtk, lookOf(vtk, SceneObjects::partKey(id, name), ownVisible && partShown(vtk, id, entry, name)));
    seeThrough = seeThrough || alphaOfPart[size_t(part)] < 255;
  }
  // A lone part in the actor's own colour, with colours per point only to ghost or hide it
  const bool lone = entry.partNames.size() <= 1 && !tinted && !anySelected && colorOfPart.isEmpty();
  const bool scalars = !lone || seeThrough;
  const double *own = entry.actor->GetProperty()->GetColor();
  const Rgb ownColor{static_cast<unsigned char>(own[0] * 255), static_cast<unsigned char>(own[1] * 255),
                     static_cast<unsigned char>(own[2] * 255)};
  for (size_t cell = 0; cell < entry.cellPart.size(); ++cell) {
    const int part = entry.cellPart[cell];
    const Rgb &color = lone ? ownColor : colorOf[size_t(part)];
    const unsigned char rgba[4] = {color[0], color[1], color[2], alphaOfPart[size_t(part)]};
    for (int corner = 0; corner < 3; ++corner)
      entry.colors->SetTypedTuple(cell * 3 + corner, rgba);
  }
  entry.colors->Modified();
  entry.surface->Modified();
  entry.actor->GetMapper()->SetScalarVisibility(scalars);
}

// Highlights the actor under a left click, and drags the preview's arrows. Runs on
// the render thread.
class MouseInteractorHighLightActor : public vtkInteractorStyleTrackballCamera {
public:
  static MouseInteractorHighLightActor *New();
  vtkTypeMacro(MouseInteractorHighLightActor,
               vtkInteractorStyleTrackballCamera);

  virtual void OnLeftButtonDown() override {
    int *clickPos = this->GetInteractor()->GetEventPosition();

    vtkNew<vtkPropPicker> picker;
    // The location's arrows are in front of everything
    if (!Data || !Data->overlay || !picker->Pick(clickPos[0], clickPos[1], 0, Data->overlay) || !picker->GetActor())
      picker->Pick(clickPos[0], clickPos[1], 0, this->GetDefaultRenderer());

    if (startFaceDrag(picker->GetActor(), clickPos) || startLocationDrag(picker->GetActor(), clickPos) ||
        startRegionDrag(picker->GetActor(), clickPos) || startCadDrag(picker->GetActor(), clickPos))
      return;

    // A click, not a drag, selects once released
    SelectionPress[0] = clickPos[0];
    SelectionPress[1] = clickPos[1];
    SelectionPressed = Data != nullptr;
    startLeftDrag();
  }

  bool dragging() const {
    return Data && (Data->draggedSide >= 0 || Data->draggedLocationAxis >= 0 || Data->draggedRegionHandle >= 0 ||
                    Data->draggedCadHandle >= 0);
  }

  virtual void OnMouseMove() override {
    if (!dragging()) {
      vtkInteractorStyleTrackballCamera::OnMouseMove();
      return;
    }
    const int *position = this->GetInteractor()->GetEventPosition();
    const double dx = position[0] - DragStart[0];
    const double dy = position[1] - DragStart[1];
    if (DragPixelsSquared > 0) {
      const double value = DragValue + (dx * DragPixels[0] + dy * DragPixels[1]) / DragPixelsSquared;
      if (Data->draggedCadHandle >= 0 && CadDragged) {
        // Numbered within its layer, which each controller knows
        const QString &layer = Data->cadHandles[size_t(Data->draggedCadHandle)].layer;
        int local = 0;
        for (int i = 0; i < Data->draggedCadHandle; ++i)
          local += Data->cadHandles[size_t(i)].layer == layer ? 1 : 0;
        CadDragged(layer, local, value);
      }
      else if (Data->draggedRegionHandle >= 0 && RegionDragged)
        RegionDragged(Data->draggedRegionHandle, value);
      else if (Data->draggedSide >= 0 && FaceDragged)
        FaceDragged(Data->draggedSide, value);
      else if (Data->draggedLocationAxis >= 0 && LocationDragged)
        LocationDragged(Data->draggedLocationAxis, value);
    }
  }

  virtual void OnLeftButtonUp() override {
    if (!dragging()) {
      vtkInteractorStyleTrackballCamera::OnLeftButtonUp();
      // A drag turns the camera; only a click selects
      const int *position = this->GetInteractor()->GetEventPosition();
      if (Data && SelectionPressed && std::abs(position[0] - SelectionPress[0]) <= 3 &&
          std::abs(position[1] - SelectionPress[1]) <= 3) {
        if (!Data->cadPickLayer.isEmpty())
          pickCadAt(position);
        else if (!Data->pointPickStl.isEmpty())
          pickPointAt(position);
        else
          selectAt(position);
      }
      SelectionPressed = false;
      return;
    }
    if (Data->draggedCadHandle >= 0) {
      setCadHandleActive(Data, Data->draggedCadHandle, false);
      if (CadReleased)
        CadReleased();
    } else if (Data->draggedRegionHandle >= 0) {
      setRegionHandleActive(Data, Data->draggedRegionHandle, false);
      if (RegionReleased)
        RegionReleased(Data->draggedRegionHandle);
    } else if (Data->draggedSide >= 0) {
      setHandleActive(Data, Data->draggedSide, false);
    } else {
      setLocationHandleActive(Data, Data->draggedLocationAxis, false);
    }
    Data->draggedSide = -1;
    Data->draggedLocationAxis = -1;
    Data->draggedRegionHandle = -1;
    Data->draggedCadHandle = -1;
    this->GetInteractor()->Render();
  }

  vtkWeakPointer<MyVtkData> Data;
  std::function<void(int side, double position)> FaceDragged;
  std::function<void(int axis, double position)> LocationDragged;
  std::function<void(int handle, double distance)> RegionDragged;
  std::function<void(int handle)> RegionReleased;
  std::function<void(const QString &id, const QStringList &parts)> PartsSelected;
  std::function<void(const QString &id, const QVector3D &point, const QVector3D &normal, double diagonal)> PointPicked;
  std::function<void(const QString &layer, int handle, double distance)> CadDragged;
  std::function<void()> CadReleased;
  // A click in the CAD layer: the key of what is under it ("" for nothing), where, in
  // metres, and the triangle's normal
  std::function<void(const QString &layer, const QString &key, const QVector3D &point, const QVector3D &normal)> CadPicked;

private:
  void pickCadAt(const int *position) {
    const QString layer = Data->cadPickLayer;
    if (!CadPicked || !Data->cadLayers.contains(layer))
      return;
    const MyVtkData::CadLayer &cad = Data->cadLayers[layer];
    vtkNew<vtkCellPicker> picker;
    picker->SetTolerance(0.0005);
    picker->PickFromListOn();
    for (const auto &actor : cad.actors) {
      if (actor->GetVisibility() && actor->GetPickable())
        picker->AddPickList(actor);
    }
    QString key;
    QVector3D point, normal;
    if (picker->Pick(position[0], position[1], 0, this->GetDefaultRenderer())) {
      key = cad.keys.value(picker->GetActor());
      const double *p = picker->GetPickPosition();
      const double *n = picker->GetPickNormal();
      point = QVector3D(p[0], p[1], p[2]);
      normal = QVector3D(n[0], n[1], n[2]);
    }
    CadPicked(layer, key, point, normal);
  }

  bool startCadDrag(vtkActor *picked, const int *clickPos) {
    if (!Data || !picked)
      return false;
    for (int index = 0; index < int(Data->cadHandles.size()); ++index) {
      const auto &handle = Data->cadHandles[size_t(index)];
      if (handle.actor != picked)
        continue;
      Data->draggedCadHandle = index;
      setCadHandleActive(Data, index, true);
      double to[3];
      for (int axis = 0; axis < 3; ++axis)
        to[axis] = handle.origin[axis] + handle.length * handle.direction[axis];
      measureAlong(handle.origin, to, handle.length, clickPos);
      DragValue = 0;
      return true;
    }
    return false;
  }

  // Every crossing of the click's ray with the STL, nearest first, so a wall behind
  // another can be reached. The normal is the triangle's own, out of the part.
  void pickPointAt(const int *position) {
    const QString id = Data->pointPickStl;
    if (!Data->actors.contains(id) || !PointPicked)
      return;
    vtkPolyData *surface = Data->actors[id].surface;
    vtkRenderer *renderer = this->GetDefaultRenderer();
    if (!surface || !renderer || surface->GetNumberOfCells() == 0)
      return;
    // The click's ray, from the camera through the clicked pixel, long enough to cross
    // the whole STL. Hits are then ordered by how far along it they are, nearest the
    // viewer first, whatever the projection or clipping range.
    vtkCamera *camera = renderer->GetActiveCamera();
    double focal[3], cameraPosition[3];
    camera->GetFocalPoint(focal);
    camera->GetPosition(cameraPosition);
    renderer->SetWorldPoint(focal[0], focal[1], focal[2], 1.0);
    renderer->WorldToDisplay();
    const double focalDepth = renderer->GetDisplayPoint()[2];
    renderer->SetDisplayPoint(position[0], position[1], focalDepth);
    renderer->DisplayToWorld();
    const double *world = renderer->GetWorldPoint();
    const double w = world[3] != 0 ? world[3] : 1;
    const double under[3] = {world[0] / w, world[1] / w, world[2] / w};
    double direction[3];
    if (camera->GetParallelProjection()) {
      camera->GetDirectionOfProjection(direction);
    } else {
      for (int axis = 0; axis < 3; ++axis)
        direction[axis] = under[axis] - cameraPosition[axis];
      if (vtkMath::Normalize(direction) == 0)
        return;
    }
    double bounds[6], center[3];
    surface->GetBounds(bounds);
    for (int axis = 0; axis < 3; ++axis)
      center[axis] = 0.5 * (bounds[2 * axis] + bounds[2 * axis + 1]);
    // From where the camera's plane meets the ray, which is in front of all a view shows
    const double reach = surface->GetLength() + std::sqrt(vtkMath::Distance2BetweenPoints(under, center));
    const double back = vtkMath::Dot(direction, under) - vtkMath::Dot(direction, cameraPosition);
    double nearPoint[3], farPoint[3];
    for (int axis = 0; axis < 3; ++axis) {
      nearPoint[axis] = under[axis] - direction[axis] * back;
      farPoint[axis] = under[axis] + direction[axis] * reach;
    }
    vtkSmartPointer<vtkCellLocator> locator = Data->actors[id].locator;
    if (!locator) {
      locator = vtkSmartPointer<vtkCellLocator>::New();
      locator->SetDataSet(surface);
      locator->BuildLocator();
      Data->actors[id].locator = locator;
    }
    vtkNew<vtkPoints> hitPoints;
    vtkNew<vtkIdList> hitCells;
    locator->IntersectWithLine(nearPoint, farPoint, 0.0, hitPoints, hitCells);

    struct Hit {
      double distance;
      double point[3];
      vtkIdType cell;
    };
    std::vector<Hit> hits;
    for (vtkIdType i = 0; i < hitPoints->GetNumberOfPoints(); ++i) {
      Hit hit{};
      hitPoints->GetPoint(i, hit.point);
      hit.cell = hitCells->GetId(i);
      const double along[3] = {hit.point[0] - nearPoint[0], hit.point[1] - nearPoint[1], hit.point[2] - nearPoint[2]};
      hit.distance = vtkMath::Dot(along, direction);
      hits.push_back(hit);
    }
    if (hits.empty())
      return;
    std::sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) { return a.distance < b.distance; });
    // A ray through an edge crosses both its triangles at one point
    const double diagonal = surface->GetLength();
    std::vector<Hit> surfaces;
    for (const Hit &hit : hits) {
      if (surfaces.empty() || hit.distance - surfaces.back().distance > 1e-6 * diagonal)
        surfaces.push_back(hit);
    }
    const Hit &chosen = surfaces[std::min<size_t>(std::max(1, Data->pickDepth) - 1, surfaces.size() - 1)];
    vtkCell *cell = surface->GetCell(chosen.cell);
    if (!cell || cell->GetNumberOfPoints() < 3)
      return;
    double a[3], b[3], c[3];
    cell->GetPoints()->GetPoint(0, a);
    cell->GetPoints()->GetPoint(1, b);
    cell->GetPoints()->GetPoint(2, c);
    const QVector3D normal = QVector3D::crossProduct(QVector3D(b[0] - a[0], b[1] - a[1], b[2] - a[2]),
                                                     QVector3D(c[0] - a[0], c[1] - a[1], c[2] - a[2]));
    if (normal.isNull())
      return;
    PointPicked(id, QVector3D(chosen.point[0], chosen.point[1], chosen.point[2]), normal.normalized(), diagonal);
  }

  void startLeftDrag() {
    const QString mode = Data ? Data->mouseMode : QString();
    if (mode != QLatin1String("pan") && mode != QLatin1String("zoom")) {
      vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
      return;
    }
    const int *position = this->GetInteractor()->GetEventPosition();
    this->FindPokedRenderer(position[0], position[1]);
    if (!this->CurrentRenderer)
      return;
    this->GrabFocus(this->EventCallbackCommand);
    if (mode == QLatin1String("pan"))
      this->StartPan();
    else
      this->StartDolly();
  }

  // A click: the object under it, or behind the one selected when it is the same spot again.
  // The Geometry tab (partSelection) selects an STL's parts, as patches are made of them,
  // and anything else as an object; elsewhere everything is an object, an STL's parts too.
  void selectAt(const int *position) {
    const bool adding = this->GetInteractor()->GetControlKey();
    const std::vector<ObjectHit> hits = objectsUnder(Data, this->GetDefaultRenderer(), position, Data->partSelection);
    QStringList candidates;
    for (const ObjectHit &hit : hits)
      candidates << hit.key;
    // Ctrl adds or removes the nearest; going behind is for a plain click
    QString chosen;
    if (adding) {
      Data->pickCycle.reset();
      chosen = candidates.value(0);
    } else {
      chosen = Data->pickCycle.pick(QPoint(position[0], position[1]), candidates);
    }
    const SceneObjects::Key key = SceneObjects::parse(chosen);
    if (Data->partSelection && key.kind == SceneObjects::Kind::Part) {
      selectPart(key.owner, key.piece, adding);
      reportObjectsOf();
      return;
    }
    // An object: the parts the Geometry tab selected give way to it, and the other way round
    if (!adding && !Data->selectedParts.isEmpty())
      selectPart({}, {}, false);
    if (chosen.isEmpty()) {
      if (adding)
        return;
      Data->selectedObjects.clear();
    } else if (adding) {
      if (!Data->selectedObjects.removeOne(chosen))
        Data->selectedObjects << chosen;
    } else {
      Data->selectedObjects = {chosen};
    }
    if (Data->inspection.xray)
      applyInspection(Data);
    else
      updateEmphasis(Data);
    this->GetInteractor()->Render();
    reportObjectsOf();
  }

  void reportObjectsOf() {
    if (Data->reportObjects)
      Data->reportObjects(Data->selectedObjects, Data->pickCycle.count(), Data->pickCycle.index(), Data->inspection.isolated);
  }

  // The Geometry tab's part selection: a part of an STL, Ctrl adding or removing one
  void selectPart(const QString &id, const QString &name, bool adding) {
    // Parts and objects are one selection to look at
    if (!name.isEmpty() && !adding)
      Data->selectedObjects.clear();
    if (name.isEmpty()) {
      // Ctrl is for adding, so a slip past the surface keeps what took a while to pick
      if (adding)
        return;
      Data->selectedStl.clear();
      Data->selectedParts.clear();
    } else if (adding && Data->selectedStl == id) {
      if (!Data->selectedParts.remove(name))
        Data->selectedParts.insert(name);
    } else {
      // A patch belongs to one STL, so another STL starts again
      Data->selectedStl = id;
      Data->selectedParts = {name};
    }
    if (Data->selectedParts.isEmpty())
      Data->selectedStl.clear();
    if (Data->inspection.xray)
      applyInspection(Data);
    else
      updateEmphasis(Data);
    this->GetInteractor()->Render();
    if (PartsSelected) {
      QStringList parts;
      if (Data->actors.contains(Data->selectedStl)) {
        for (const QString &part : Data->actors[Data->selectedStl].partNames) {
          if (Data->selectedParts.contains(part))
            parts << part;
        }
      }
      PartsSelected(Data->selectedStl, parts);
    }
  }

  bool startFaceDrag(vtkActor *picked, const int *clickPos) {
    if (!Data || !picked)
      return false;
    for (int side = 0; side < 6; ++side) {
      if (Data->previewHandles[side] != picked)
        continue;
      Data->draggedSide = side;
      setHandleActive(Data, side, true);
      measureDrag(picked, side / 2, clickPos);
      return true;
    }
    return false;
  }

  bool startLocationDrag(vtkActor *picked, const int *clickPos) {
    if (!Data || !picked)
      return false;
    for (int axis = 0; axis < 3; ++axis) {
      if (Data->locationHandles[axis] != picked)
        continue;
      Data->draggedLocationAxis = axis;
      setLocationHandleActive(Data, axis, true);
      measureDrag(picked, axis, clickPos);
      return true;
    }
    return false;
  }

  bool startRegionDrag(vtkActor *picked, const int *clickPos) {
    if (!Data || !picked)
      return false;
    for (int index = 0; index < int(Data->regionHandles.size()); ++index) {
      const auto &handle = Data->regionHandles[index];
      if (handle.actor != picked)
        continue;
      Data->draggedRegionHandle = index;
      setRegionHandleActive(Data, index, true);
      // Distance from where it is now, along its own direction
      double to[3];
      for (int axis = 0; axis < 3; ++axis)
        to[axis] = handle.origin[axis] + handle.length * handle.direction[axis];
      measureAlong(handle.origin, to, handle.length, clickPos);
      DragValue = 0;
      return true;
    }
    return false;
  }

  void measureAlong(const double *from, const double *to, double length, const int *clickPos) {
    DragStart[0] = clickPos[0];
    DragStart[1] = clickPos[1];
    double a[3], b[3];
    vtkRenderer *renderer = this->GetDefaultRenderer();
    ComputeWorldToDisplay(renderer, from[0], from[1], from[2], a);
    ComputeWorldToDisplay(renderer, to[0], to[1], to[2], b);
    DragPixels[0] = (b[0] - a[0]) / length;
    DragPixels[1] = (b[1] - a[1]) / length;
    const double onScreen = std::hypot(b[0] - a[0], b[1] - a[1]);
    // An arrow pointing at the viewer has no direction to drag in
    DragPixelsSquared = onScreen < 4 ? 0 : DragPixels[0] * DragPixels[0] + DragPixels[1] * DragPixels[1];
    this->GetInteractor()->Render();
  }

  void measureDrag(vtkActor *picked, int axis, const int *clickPos) {
    DragStart[0] = clickPos[0];
    DragStart[1] = clickPos[1];

    // How far on screen one unit along the axis is, where the arrow is now
    const double *from = picked->GetPosition();
    DragValue = from[axis];
    double to[3] = {from[0], from[1], from[2]};
    const double length = picked->GetScale()[0];
    to[axis] += length;
    double a[3], b[3];
    vtkRenderer *renderer = this->GetDefaultRenderer();
    ComputeWorldToDisplay(renderer, from[0], from[1], from[2], a);
    ComputeWorldToDisplay(renderer, to[0], to[1], to[2], b);
    DragPixels[0] = (b[0] - a[0]) / length;
    DragPixels[1] = (b[1] - a[1]) / length;
    const double onScreen = std::hypot(b[0] - a[0], b[1] - a[1]);
    // An arrow pointing at the viewer has no direction to drag in
    DragPixelsSquared = onScreen < 4 ? 0 : DragPixels[0] * DragPixels[0] + DragPixels[1] * DragPixels[1];
    this->GetInteractor()->Render();
  }

  int DragStart[2] = {0, 0};
  double DragValue = 0;
  double DragPixels[2] = {0, 0};
  double DragPixelsSquared = 0;
  bool SelectionPressed = false;
  int SelectionPress[2] = {0, 0};
};

vtkStandardNewMacro(MouseInteractorHighLightActor);

// Rows: screen right, screen up, and focal point to camera
void cameraFrame(const double position[3], const double focal[3], const double up[3], double frame[3][3]) {
  double back[3] = {position[0] - focal[0], position[1] - focal[1], position[2] - focal[2]};
  vtkMath::Normalize(back);
  double right[3], trueUp[3];
  vtkMath::Cross(up, back, right);
  vtkMath::Normalize(right);
  vtkMath::Cross(back, right, trueUp);
  for (int i = 0; i < 3; ++i) {
    frame[0][i] = right[i];
    frame[1][i] = trueUp[i];
    frame[2][i] = back[i];
  }
}

// The shortest rotation between two camera frames
void interpolateFrames(const double from[3][3], const double to[3][3], double t, double result[3][3]) {
  double a[4], b[4], q[4];
  vtkMath::Matrix3x3ToQuaternion(from, a);
  vtkMath::Matrix3x3ToQuaternion(to, b);
  double dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
  if (dot < 0) {
    dot = -dot;
    for (double &value : b)
      value = -value;
  }
  double wa = 1 - t, wb = t;
  if (dot < 0.9995) {
    const double angle = std::acos(dot);
    wa = std::sin((1 - t) * angle) / std::sin(angle);
    wb = std::sin(t * angle) / std::sin(angle);
  }
  double length = 0;
  for (int i = 0; i < 4; ++i) {
    q[i] = wa * a[i] + wb * b[i];
    length += q[i] * q[i];
  }
  length = std::sqrt(length);
  for (double &value : q)
    value /= length;
  vtkMath::QuaternionToMatrix3x3(q, result);
}

QVariantMap actorBounds(const MyVtkData *vtk) {
  QVariantMap all;
  for (auto it = vtk->actors.cbegin(); it != vtk->actors.cend(); ++it) {
    double *b = it.value().actor->GetBounds();
    all[it.key()] = QVariantList{b[0], b[1], b[2], b[3], b[4], b[5]};
  }
  return all;
}

// Gives an STL's actor what the reader made of it: its surface, parts, and colours
void setUpParts(MyVtkData *vtk, const QString &id, ActorEntry &entry, const LoadedStl &loaded) {
  entry.partNames = loaded.partNames;
  entry.cellPart = loaded.cellPart;
  entry.surface = loaded.surface;
  entry.colors = loaded.colors;
  entry.locator = loaded.locator;
  auto *mapper = vtkPolyDataMapper::SafeDownCast(entry.actor->GetMapper());
  mapper->SetInputData(entry.surface);
  mapper->SetColorModeToDirectScalars();
  mapper->SetScalarModeToUsePointData();
  paintParts(vtk, id, entry);
}

const double kGeometryColor[3] = {0.60, 0.62, 0.65};

// The view's name of the highlighted patch: <region>/<patch> in a split mesh, else the patch;
// empty when none is, or the mesh has no such patch
QString highlightedPatch(const MyVtkData *vtk) {
  if (vtk->highlightPatch.isEmpty())
    return {};
  const QString inRegion = vtk->highlightRegion + QLatin1Char('/') + vtk->highlightPatch;
  if (!vtk->highlightRegion.isEmpty() && vtk->meshPatches.contains(inRegion))
    return inRegion;
  return vtk->meshPatches.contains(vtk->highlightPatch) ? vtk->highlightPatch : QString();
}

// A patch of unknown type, such as one of an older mesh, looks like a wall
void setMeshPatchColor(MyVtkData *vtk, const QString &name, vtkActor *actor) {
  if (name == highlightedPatch(vtk)) {
    actor->GetProperty()->SetColor(kSelectedColor[0] / 255.0, kSelectedColor[1] / 255.0, kSelectedColor[2] / 255.0);
    return;
  }
  // A region's patch, <region>/<patch>, in its region's colour
  const int slash = name.indexOf(QLatin1Char('/'));
  if (slash > 0) {
    const QColor tint(vtk->regionColors.value(name.left(slash), QStringLiteral("#9aa3b2")).toString());
    actor->GetProperty()->SetColor(tint.redF(), tint.greenF(), tint.blueF());
    return;
  }
  const unsigned char *color = patchTypeColor(vtk->patchTypes.value(name).toString());
  if (color)
    actor->GetProperty()->SetColor(color[0] / 255.0, color[1] / 255.0, color[2] / 255.0);
  else
    actor->GetProperty()->SetColor(kGeometryColor[0], kGeometryColor[1], kGeometryColor[2]);
}

void removeGeometry(MyVtkData *vtk, const ActorEntry &entry) {
  vtk->renderer->RemoveActor(entry.actor);
  if (entry.edges)
    vtk->renderer->RemoveActor(entry.edges);
}

// Round numbers, and rebuilt only when they change. Fades out, as in a view that
// goes on for ever.
void updateBackdrop(MyVtkData *vtk) {
  double bounds[6];
  vtk->renderer->ComputeVisiblePropBounds(bounds);
  double reach = 0;
  if (bounds[0] <= bounds[1]) {
    for (const double value : bounds)
      reach = std::max(reach, std::abs(value));
  }
  if (reach <= 0)
    reach = 1;
  const double magnitude = std::pow(10.0, std::floor(std::log10(reach)));
  const double scaled = reach / magnitude;
  const double step = magnitude * (scaled < 2 ? 0.2 : scaled < 5 ? 0.5 : 1);
  const double half = step * std::ceil(4 * reach / step);
  if (step == vtk->gridStep && half == vtk->gridHalf)
    return;
  vtk->gridStep = step;
  vtk->gridHalf = half;

  vtkNew<vtkPoints> points;
  vtkNew<vtkCellArray> lines;
  vtkNew<vtkUnsignedCharArray> colors;
  colors->SetNumberOfComponents(4);
  const auto addPoint = [&](double x, double y, double z, unsigned char r, unsigned char g, unsigned char b, unsigned char a) {
    colors->InsertNextTuple4(r, g, b, a);
    return points->InsertNextPoint(x, y, z);
  };
  const int count = static_cast<int>(std::round(half / step));
  const auto gridPoint = [&](double x, double y) {
    const double fade = std::max(0.0, 1 - std::hypot(x, y) / half);
    const ViewPalette &palette = viewPalette(vtk);
    return addPoint(x, y, 0, palette.grid[0], palette.grid[1], palette.grid[2],
                    static_cast<unsigned char>(palette.gridAlpha * fade));
  };
  for (int line = -count; line <= count; ++line) {
    for (int along = -count; along < count; ++along) {
      const double at = line * step, from = along * step, to = (along + 1) * step;
      lines->InsertNextCell(2);
      lines->InsertCellPoint(gridPoint(at, from));
      lines->InsertCellPoint(gridPoint(at, to));
      lines->InsertNextCell(2);
      lines->InsertCellPoint(gridPoint(from, at));
      lines->InsertCellPoint(gridPoint(to, at));
    }
  }
  vtkNew<vtkPolyData> grid;
  grid->SetPoints(points);
  grid->SetLines(lines);
  grid->GetPointData()->SetScalars(colors);
  vtkPolyDataMapper::SafeDownCast(vtk->grid->GetMapper())->SetInputData(grid);

  // Each axis bright in its positive direction
  vtkNew<vtkPoints> axisPoints;
  vtkNew<vtkCellArray> axisLines;
  vtkNew<vtkUnsignedCharArray> axisColors;
  axisColors->SetNumberOfComponents(4);
  const unsigned char axisRgb[3][3] = {{229, 84, 79}, {77, 181, 92}, {84, 120, 245}};
  for (int axis = 0; axis < 3; ++axis) {
    for (const int sign : {1, -1}) {
      double end[3] = {0, 0, 0};
      end[axis] = sign * half;
      const unsigned char alpha = sign > 0 ? 255 : 90;
      axisLines->InsertNextCell(2);
      axisLines->InsertCellPoint(axisPoints->InsertNextPoint(0, 0, 0));
      axisLines->InsertCellPoint(axisPoints->InsertNextPoint(end));
      for (int corner = 0; corner < 2; ++corner)
        axisColors->InsertNextTuple4(axisRgb[axis][0], axisRgb[axis][1], axisRgb[axis][2], alpha);
    }
  }
  vtkNew<vtkPolyData> axes;
  axes->SetPoints(axisPoints);
  axes->SetLines(axisLines);
  axes->GetPointData()->SetScalars(axisColors);
  vtkPolyDataMapper::SafeDownCast(vtk->axes->GetMapper())->SetInputData(axes);
}

vtkSmartPointer<vtkActor> backdropActor(MyVtkData *vtk, double lineWidth) {
  vtkNew<vtkPolyDataMapper> mapper;
  mapper->SetColorModeToDirectScalars();
  auto actor = vtkSmartPointer<vtkActor>::New();
  actor->SetMapper(mapper);
  actor->SetPickable(false);
  actor->ForceTranslucentOn();
  actor->GetProperty()->SetLighting(false);
  actor->GetProperty()->SetLineWidth(lineWidth);
  vtk->backdrop->AddActor(actor);
  return actor;
}

void applyGeometryDisplay(MyVtkData *vtk, const ActorEntry &entry) {
  bool shown = entry.visible && vtk->geometryVisible && !vtk->geometryHidden;
  // Isolation or X-ray: drawn while any part is, its edges while any is solid
  bool anySolid = shown;
  const QString id = vtk->actorToId.value(entry.actor.Get());
  if (shown && (vtk->inspection.xray || vtk->inspection.isolating() || !vtk->hiddenParts.value(id).isEmpty())) {
    bool anyDrawn = false;
    anySolid = false;
    const QStringList parts = entry.partNames.isEmpty() ? QStringList{QString()} : entry.partNames;
    for (const QString &part : parts) {
      const SceneObjects::Look look = lookOf(vtk, SceneObjects::partKey(id, part), partShown(vtk, id, entry, part));
      anyDrawn = anyDrawn || look != SceneObjects::Look::Hidden;
      anySolid = anySolid || look == SceneObjects::Look::Normal;
    }
    shown = anyDrawn;
  }
  entry.actor->SetVisibility(shown);
  const bool wireframe = vtk->geometryStyle == QLatin1String("wireframe");
  entry.actor->GetProperty()->SetRepresentation(wireframe ? VTK_WIREFRAME : VTK_SURFACE);
  entry.actor->GetProperty()->SetLighting(vtk->geometryStyle != QLatin1String("solid"));
  double opacity = entry.opacity;
  if (vtk->geometryStyle == QLatin1String("transparent"))
    opacity = std::min(opacity, vtk->seeThroughOpacity);
  // Placing a location: the geometry it is placed in stands out, the others nearly gone
  double faded = 0.25;
  if (!vtk->geometryFocus.isEmpty())
    faded = vtk->actors.value(vtk->geometryFocus).actor == entry.actor ? 0.45 : 0.06;
  // The patch Boundary Conditions edits stands out from the geometry as from the mesh
  if (!highlightedPatch(vtk).isEmpty())
    opacity = std::min(opacity, 0.08);
  entry.actor->GetProperty()->SetOpacity(vtk->geometryFaded ? std::min(opacity, faded) : opacity);
  entry.actor->SetPickable(!vtk->geometryFaded);
  if (entry.edges)
    entry.edges->SetVisibility(shown && anySolid && !wireframe && !vtk->geometryFaded);
}

// The other side of an interface a/a_to_b, b/b_to_a, if the mesh has it; else empty
QString interfaceTwin(const MyVtkData *vtk, const QString &name) {
  const int slash = name.indexOf(QLatin1Char('/'));
  if (slash <= 0)
    return {};
  const QString region = name.left(slash);
  const QString patch = name.mid(slash + 1);
  if (!patch.startsWith(region + QStringLiteral("_to_")))
    return {};
  const QString other = patch.mid(region.size() + 4);
  const QString twin = other + QLatin1Char('/') + other + QStringLiteral("_to_") + region;
  return vtk->meshPatches.contains(twin) ? twin : QString();
}

// An interface whose other side is drawn instead: the same faces, drawn once. Its twin
// hidden, it shows; with its eye turned on last it shows instead of its twin; otherwise
// the side of the region listed later is drawn (inside the default region, listed
// first), so an inner region's colour shows through its neighbour
bool coveredInterface(const MyVtkData *vtk, const QString &name) {
  const QString twin = interfaceTwin(vtk, name);
  if (twin.isEmpty() || vtk->hiddenPatches.contains(twin) || vtk->preferredInterfaces.contains(name))
    return false;
  if (vtk->preferredInterfaces.contains(twin))
    return true;
  const QString region = name.left(name.indexOf(QLatin1Char('/')));
  const QString other = twin.left(twin.indexOf(QLatin1Char('/')));
  const qsizetype here = vtk->regionOrder.indexOf(region), there = vtk->regionOrder.indexOf(other);
  return here >= 0 && there >= 0 ? here < there : region < other;
}

QStringList coveredInterfaces(const MyVtkData *vtk) {
  QStringList covered;
  for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it)
    if (coveredInterface(vtk, it.key()))
      covered << it.key();
  return covered;
}

bool meshPatchShown(const MyVtkData *vtk, const QString &name) {
  return vtk->meshVisible && !vtk->hiddenPatches.contains(name) && !coveredInterface(vtk, name);
}

void applyMeshDisplay(MyVtkData *vtk, const QString &name, vtkActor *patch) {
  // The patch being edited stands out whatever the style, even one hidden or inside
  // another region; the rest fade so it can be seen through them
  const QString highlighted = highlightedPatch(vtk);
  if (!highlighted.isEmpty() && name == highlighted) {
    patch->SetVisibility(vtk->meshVisible && !vtk->showingResults);
    patch->GetProperty()->SetRepresentation(VTK_SURFACE);
    patch->GetProperty()->SetLighting(true);
    patch->GetProperty()->SetOpacity(1.0);
    // A fine mesh's edge lines would make it look black rather than green
    patch->GetProperty()->SetEdgeVisibility(false);
    // Bright from every side, not olive where the light is low
    patch->GetProperty()->SetAmbient(0.45);
    patch->GetProperty()->SetDiffuse(0.7);
    setMeshPatchColor(vtk, name, patch);
    return;
  }
  patch->GetProperty()->SetEdgeVisibility(true);
  patch->GetProperty()->SetAmbient(0.0);
  patch->GetProperty()->SetDiffuse(1.0);
  setMeshPatchColor(vtk, name, patch);
  const SceneObjects::Look look = lookOf(vtk, SceneObjects::patchKey(name), meshPatchShown(vtk, name));
  // Results showing keep the mesh hidden until they are cleared
  patch->SetVisibility(look != SceneObjects::Look::Hidden && !vtk->showingResults);
  const bool wireframe = vtk->meshStyle == QLatin1String("wireframe");
  patch->GetProperty()->SetRepresentation(wireframe ? VTK_WIREFRAME : VTK_SURFACE);
  patch->GetProperty()->SetLighting(vtk->meshStyle != QLatin1String("solid"));
  // See-through keeps whatever is inside the outer patches in sight
  double opacity = vtk->meshStyle == QLatin1String("transparent") ? vtk->seeThroughOpacity : 1.0;
  // Faded, regions inside it show through even a solid style
  if (vtk->meshFaded)
    opacity = std::min(opacity, 0.12);
  if (!highlighted.isEmpty())
    opacity = std::min(opacity, 0.08);
  if (look == SceneObjects::Look::Ghost) {
    opacity = std::min(opacity, vtk->inspection.ghostOpacity);
    // A ghost's edge lines would draw it dark again
    patch->GetProperty()->SetEdgeVisibility(false);
  } else if (SceneObjects::coveredBy(effectiveSelection(vtk), SceneObjects::patchKey(name))) {
    // Selected: solid in the selection's colour, whatever the style, without edge lines,
    // which would make a fine mesh look dark
    patch->GetProperty()->SetColor(kSelectionColor[0], kSelectionColor[1], kSelectionColor[2]);
    patch->GetProperty()->SetEdgeVisibility(false);
    patch->GetProperty()->SetRepresentation(VTK_SURFACE);
    patch->GetProperty()->SetAmbient(0.3);
    patch->GetProperty()->SetDiffuse(0.8);
    opacity = highlighted.isEmpty() ? 1.0 : opacity;
  }
  patch->GetProperty()->SetOpacity(opacity);
}

// A CAD item's surface in the geometry style, if it is the model's own: a marker (a plug,
// a region) keeps its colour and opacity whatever the style
// A project CAD item's bodies, each in the item's colour with its look's alpha: hidden by
// its eye or isolation, ghosted by X-ray. Drawn wholly when none is either.
// How opaque a CAD surface is drawn: its own (faint when left out or suppressed), See-through's,
// and faint while Boundary Conditions highlights a patch
double cadOpacity(const MyVtkData *vtk, const MyVtkData::CadLayer::Surface &surface) {
  double opacity = surface.opacity;
  if (surface.styled) {
    // See-through sets how opaque it is; one faint already (left out, suppressed) stays so
    if (vtk->geometryStyle == QLatin1String("transparent"))
      opacity = opacity < 0.3 ? std::min(opacity, vtk->seeThroughOpacity) : vtk->seeThroughOpacity;
    // The patch Boundary Conditions edits stands out from the CAD as from the mesh
    if (!highlightedPatch(vtk).isEmpty())
      opacity = std::min(opacity, 0.08);
  }
  return opacity;
}

void paintCadBodies(MyVtkData *vtk, const MyVtkData::CadLayer::Surface &surface, bool layerVisible) {
  if (surface.object.isEmpty() || !surface.drawn)
    return;
  // The project's CAD is geometry, which the Geometry row's eye shows or hides as a whole
  layerVisible = layerVisible && vtk->geometryVisible;
  const size_t count = surface.bodies.size();
  std::vector<unsigned char> alpha(count, 255);
  std::vector<bool> selected(count, false);
  const QStringList selection = effectiveSelection(vtk);
  bool partial = false, anyDrawn = false, anySelected = false;
  for (size_t index = 0; index < count; ++index) {
    const QString key = SceneObjects::bodyKey(surface.object, int(index));
    const bool own = layerVisible && !(index < surface.bodyHidden.size() && surface.bodyHidden[index]);
    alpha[index] = alphaOf(vtk, lookOf(vtk, key, own));
    selected[index] = SceneObjects::coveredBy(selection, key);
    partial = partial || alpha[index] < 255;
    anyDrawn = anyDrawn || alpha[index] > 0;
    anySelected = anySelected || selected[index];
  }
  // A faint surface (a suppressed part, See-through) with bodies selected: its faintness goes
  // into the colours of the others, so those selected are drawn solid, as a selected STL part
  // or mesh patch is; not while Boundary Conditions highlights a patch, which everything yields to
  const double opacity = cadOpacity(vtk, surface);
  const bool lifted = anySelected && opacity < 1 && highlightedPatch(vtk).isEmpty();
  const std::vector<unsigned char> edgeAlpha = alpha;
  const bool edgePartial = partial;
  if (lifted) {
    for (size_t index = 0; index < count; ++index) {
      if (!selected[index])
        alpha[index] = static_cast<unsigned char>(std::lround(alpha[index] * opacity));
    }
    partial = true;
  }
  surface.actor->GetProperty()->SetOpacity(lifted ? 1.0 : opacity);
  // tint: the selected bodies in the selection's colour (the surface, not its edge lines)
  const auto paint = [&](vtkPolyData *data, const std::array<double, 3> &color, vtkActor *actor, bool tint,
                         const std::vector<unsigned char> &alpha, bool partial) {
    if (!data || !actor)
      return;
    auto *bodyOf = vtkIntArray::SafeDownCast(data->GetCellData()->GetArray(kCadBodyArray));
    auto *mapper = vtkPolyDataMapper::SafeDownCast(actor->GetMapper());
    if (!bodyOf || !(partial || (tint && anySelected))) {
      mapper->ScalarVisibilityOff();
      return;
    }
    // By point, each point taking its triangle's body's colour (a body's points are its own):
    // colours by cell left the opaque surface undrawn, as they did an STL's
    auto colors = vtkUnsignedCharArray::SafeDownCast(data->GetPointData()->GetArray("storm_colors"));
    if (!colors) {
      colors = vtkUnsignedCharArray::New();
      colors->SetName("storm_colors");
      colors->SetNumberOfComponents(4);
      data->GetPointData()->AddArray(colors);
      colors->Delete();
    }
    colors->SetNumberOfTuples(data->GetNumberOfPoints());
    const unsigned char rgb[3] = {static_cast<unsigned char>(color[0] * 255), static_cast<unsigned char>(color[1] * 255),
                                  static_cast<unsigned char>(color[2] * 255)};
    const unsigned char plain[4] = {rgb[0], rgb[1], rgb[2], 255};
    for (vtkIdType point = 0; point < data->GetNumberOfPoints(); ++point)
      colors->SetTypedTuple(point, plain);
    vtkNew<vtkIdList> corners;
    for (vtkIdType cell = 0; cell < data->GetNumberOfCells(); ++cell) {
      const int body = bodyOf->GetValue(cell);
      if (body < 0 || size_t(body) >= count)
        continue;
      const unsigned char *c = tint && selected[size_t(body)] ? kSelectionTint : rgb;
      const unsigned char rgba[4] = {c[0], c[1], c[2], alpha[size_t(body)]};
      data->GetCellPoints(cell, corners);
      for (vtkIdType corner = 0; corner < corners->GetNumberOfIds(); ++corner)
        colors->SetTypedTuple(corners->GetId(corner), rgba);
    }
    colors->Modified();
    data->Modified();
    mapper->SetScalarModeToUsePointFieldData();
    mapper->SelectColorArray("storm_colors");
    mapper->SetColorModeToDirectScalars();
    mapper->ScalarVisibilityOn();
  };
  paint(surface.drawn, surface.color, surface.actor, true, alpha, partial);
  paint(surface.drawnEdges, {0.12, 0.13, 0.15}, surface.edges, false, edgeAlpha, edgePartial);
  surface.actor->SetVisibility(layerVisible && anyDrawn);
  if (surface.edges)
    surface.edges->SetVisibility(layerVisible && anyDrawn);
}

void applyCadDisplay(MyVtkData *vtk, const MyVtkData::CadLayer::Surface &surface) {
  if (surface.styled) {
    const QString &style = vtk->geometryStyle;
    surface.actor->GetProperty()->SetRepresentation(style == QLatin1String("wireframe") ? VTK_WIREFRAME : VTK_SURFACE);
    surface.actor->GetProperty()->SetLighting(style != QLatin1String("solid"));
  }
  // The surface's own opacity is paintCadBodies', which may lift it for a selection
  const double opacity = cadOpacity(vtk, surface);
  surface.actor->GetProperty()->SetOpacity(opacity);
  if (surface.edges)
    surface.edges->GetProperty()->SetOpacity(std::min(1.0, opacity + 0.2));
}

void applyCadDisplay(MyVtkData *vtk) {
  for (const auto &layer : vtk->cadLayers) {
    for (const auto &surface : layer.surfaces) {
      applyCadDisplay(vtk, surface);
      paintCadBodies(vtk, surface, layer.visible);
    }
  }
}

// Every object the scene has, containers and leaves, by SceneObjects key
QStringList existingObjects(const MyVtkData *vtk) {
  QStringList keys;
  for (auto it = vtk->actors.cbegin(); it != vtk->actors.cend(); ++it) {
    keys << SceneObjects::stlKey(it.key());
    for (const QString &part : it.value().partNames)
      keys << SceneObjects::partKey(it.key(), part);
  }
  for (const auto &layer : vtk->cadLayers) {
    for (const auto &surface : layer.surfaces) {
      if (surface.object.isEmpty())
        continue;
      keys << SceneObjects::cadKey(surface.object);
      for (size_t index = 0; index < surface.bodies.size(); ++index)
        keys << SceneObjects::bodyKey(surface.object, int(index));
    }
  }
  QSet<QString> regions;
  for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it) {
    keys << SceneObjects::patchKey(it.key());
    const qsizetype slash = it.key().indexOf(QLatin1Char('/'));
    if (slash > 0)
      regions.insert(it.key().left(slash));
  }
  for (const QString &region : regions)
    keys << SceneObjects::regionKey(region);
  return keys;
}

void tellObjects(MyVtkData *vtk) {
  if (vtk->reportObjects)
    vtk->reportObjects(vtk->selectedObjects, vtk->pickCycle.count(), vtk->pickCycle.index(), vtk->inspection.isolated);
}

void pruneObjects(MyVtkData *vtk) {
  const QStringList existing = existingObjects(vtk);
  QStringList kept;
  for (const QString &key : std::as_const(vtk->selectedObjects)) {
    if (existing.contains(key))
      kept << key;
  }
  const QStringList isolated = vtk->inspection.isolated;
  vtk->inspection.keepIsolated(existing);
  if (kept == vtk->selectedObjects && isolated == vtk->inspection.isolated)
    return;
  vtk->selectedObjects = kept;
  vtk->pickCycle.reset();
  if (isolated != vtk->inspection.isolated || vtk->inspection.xray)
    applyInspection(vtk);
  else
    updateEmphasis(vtk);
  tellObjects(vtk);
}

// The triangles of some of an STL's parts
vtkSmartPointer<vtkPolyData> partsOf(const ActorEntry &entry, const QSet<int> &parts) {
  auto subset = vtkSmartPointer<vtkPolyData>::New();
  if (!entry.surface)
    return subset;
  vtkNew<vtkPoints> points;
  vtkNew<vtkCellArray> triangles;
  vtkPoints *all = entry.surface->GetPoints();
  for (size_t cell = 0; cell < entry.cellPart.size(); ++cell) {
    if (!parts.contains(entry.cellPart[cell]))
      continue;
    triangles->InsertNextCell(3);
    for (int corner = 0; corner < 3; ++corner)
      triangles->InsertCellPoint(points->InsertNextPoint(all->GetPoint(vtkIdType(cell * 3 + corner))));
  }
  subset->SetPoints(points);
  subset->SetPolys(triangles);
  return subset;
}

const MyVtkData::CadLayer::Surface *cadSurface(const MyVtkData *vtk, const QString &object) {
  for (const auto &layer : vtk->cadLayers) {
    for (const auto &surface : layer.surfaces) {
      if (surface.object == object)
        return &surface;
    }
  }
  return nullptr;
}

// The selection painted solid in its own colour, in place, where the rest is drawn: an STL's
// parts by their point colours, a CAD item's bodies by their cell colours, a mesh patch by
// its colour. Nothing is drawn on top, so only what faces the camera costs anything.
void updateEmphasis(MyVtkData *vtk) {
  for (auto it = vtk->actors.cbegin(); it != vtk->actors.cend(); ++it)
    paintParts(vtk, it.key(), it.value());
  applyCadDisplay(vtk);
  for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it)
    applyMeshDisplay(vtk, it.key(), it.value());
}

void applyInspection(MyVtkData *vtk) {
  for (auto it = vtk->actors.cbegin(); it != vtk->actors.cend(); ++it) {
    paintParts(vtk, it.key(), it.value());
    applyGeometryDisplay(vtk, it.value());
  }
  applyCadDisplay(vtk);
  for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it)
    applyMeshDisplay(vtk, it.key(), it.value());
  if (vtk->renderer)
    vtk->renderer->ResetCameraClippingRange();
}

// Where a locator's surface meets the segment from a to b: the cells, and how far along the
// ray, scaled to the view's metres, each is from a
void crossings(vtkCellLocator *locator, const double a[3], const double b[3], double scale, const double direction[3],
               const std::function<void(vtkIdType cell, double distance)> &hit) {
  vtkNew<vtkPoints> points;
  vtkNew<vtkIdList> cells;
  locator->IntersectWithLine(a, b, 0.0, points, cells);
  for (vtkIdType i = 0; i < points->GetNumberOfPoints(); ++i) {
    double p[3];
    points->GetPoint(i, p);
    const double along[3] = {(p[0] - a[0]) * scale, (p[1] - a[1]) * scale, (p[2] - a[2]) * scale};
    hit(cells->GetId(i), vtkMath::Dot(along, direction));
  }
}

std::vector<ObjectHit> objectsUnder(MyVtkData *vtk, vtkRenderer *renderer, const int *position, bool partsApart) {
  std::vector<ObjectHit> hits;
  if (!renderer)
    return hits;
  // The click's ray from in front of everything the view shows to beyond it
  double bounds[6];
  renderer->ComputeVisiblePropBounds(bounds);
  if (bounds[0] > bounds[1])
    return hits;
  vtkCamera *camera = renderer->GetActiveCamera();
  double focal[3], eye[3];
  camera->GetFocalPoint(focal);
  camera->GetPosition(eye);
  renderer->SetWorldPoint(focal[0], focal[1], focal[2], 1.0);
  renderer->WorldToDisplay();
  const double focalDepth = renderer->GetDisplayPoint()[2];
  renderer->SetDisplayPoint(position[0], position[1], focalDepth);
  renderer->DisplayToWorld();
  const double *world = renderer->GetWorldPoint();
  const double w = world[3] != 0 ? world[3] : 1;
  const double under[3] = {world[0] / w, world[1] / w, world[2] / w};
  double direction[3];
  if (camera->GetParallelProjection()) {
    camera->GetDirectionOfProjection(direction);
  } else {
    for (int axis = 0; axis < 3; ++axis)
      direction[axis] = under[axis] - eye[axis];
    if (vtkMath::Normalize(direction) == 0)
      return hits;
  }
  const double center[3] = {(bounds[0] + bounds[1]) / 2, (bounds[2] + bounds[3]) / 2, (bounds[4] + bounds[5]) / 2};
  const double diagonal = std::sqrt(std::pow(bounds[1] - bounds[0], 2) + std::pow(bounds[3] - bounds[2], 2) + std::pow(bounds[5] - bounds[4], 2));
  const double reach = diagonal + std::sqrt(vtkMath::Distance2BetweenPoints(under, center));
  double nearPoint[3], farPoint[3];
  for (int axis = 0; axis < 3; ++axis) {
    nearPoint[axis] = under[axis] - direction[axis] * reach;
    farPoint[axis] = under[axis] + direction[axis] * reach;
  }
  QHash<QString, double> nearest;
  const auto record = [&](const QString &key, double distance) {
    if (!nearest.contains(key) || distance < nearest[key])
      nearest[key] = distance;
  };
  const QStringList selection = effectiveSelection(vtk);

  for (auto it = vtk->actors.begin(); it != vtk->actors.end(); ++it) {
    ActorEntry &entry = it.value();
    if (!entry.actor->GetVisibility() || !entry.locator || vtk->geometryFaded)
      continue;
    const QString id = it.key();
    const bool whole = !partsApart && entry.partNames.size() <= 1;
    crossings(entry.locator, nearPoint, farPoint, 1.0, direction, [&](vtkIdType cell, double distance) {
      if (cell < 0 || cell >= vtkIdType(entry.cellPart.size()))
        return;
      const QString part = entry.partNames.value(entry.cellPart[size_t(cell)]);
      const QString leaf = SceneObjects::partKey(id, part);
      if (!vtk->inspection.pickable(leaf, partShown(vtk, id, entry, part), selection))
        return;
      record(whole ? SceneObjects::stlKey(id) : leaf, distance);
    });
  }
  for (auto &layer : vtk->cadLayers) {
    for (auto &surface : layer.surfaces) {
      if (surface.object.isEmpty() || !surface.drawn || !surface.actor->GetVisibility())
        continue;
      if (!surface.locator) {
        surface.locator = vtkSmartPointer<vtkCellLocator>::New();
        surface.locator->SetDataSet(surface.drawn);
        surface.locator->BuildLocator();
      }
      auto *bodyOf = vtkIntArray::SafeDownCast(surface.drawn->GetCellData()->GetArray(kCadBodyArray));
      if (!bodyOf)
        continue;
      const double scale = surface.scale > 0 ? surface.scale : 1;
      const double a[3] = {nearPoint[0] / scale, nearPoint[1] / scale, nearPoint[2] / scale};
      const double b[3] = {farPoint[0] / scale, farPoint[1] / scale, farPoint[2] / scale};
      crossings(surface.locator, a, b, scale, direction, [&](vtkIdType cell, double distance) {
        const int body = bodyOf->GetValue(cell);
        const bool own = !(body >= 0 && size_t(body) < surface.bodyHidden.size() && surface.bodyHidden[size_t(body)]);
        const QString leaf = SceneObjects::bodyKey(surface.object, body);
        if (vtk->inspection.pickable(leaf, own, selection))
          record(leaf, distance);
      });
    }
  }
  if (!vtk->showingResults) {
    for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it) {
      if (!it.value()->GetVisibility() || vtk->meshFaded)
        continue;
      const QString leaf = SceneObjects::patchKey(it.key());
      if (!vtk->inspection.pickable(leaf, meshPatchShown(vtk, it.key()), selection))
        continue;
      vtkSmartPointer<vtkCellLocator> &locator = vtk->patchLocators[it.key()];
      if (!locator) {
        auto *data = vtkDataSet::SafeDownCast(it.value()->GetMapper()->GetInputDataObject(0, 0));
        if (!data || data->GetNumberOfCells() == 0)
          continue;
        locator = vtkSmartPointer<vtkCellLocator>::New();
        locator->SetDataSet(data);
        locator->BuildLocator();
      }
      crossings(locator, nearPoint, farPoint, 1.0, direction, [&](vtkIdType, double distance) { record(leaf, distance); });
    }
  }
  for (auto it = nearest.cbegin(); it != nearest.cend(); ++it)
    hits.push_back({it.key(), it.value()});
  // Nearest first; one surface drawn over another at the same place by name, so the order
  // stays the same from one click to the next
  std::sort(hits.begin(), hits.end(), [diagonal](const ObjectHit &a, const ObjectHit &b) {
    if (std::abs(a.distance - b.distance) > 1e-9 * std::max(1.0, diagonal))
      return a.distance < b.distance;
    return a.key < b.key;
  });
  return hits;
}

void removeMeshPatches(MyVtkData *vtk) {
  for (const auto &patch : vtk->meshPatches)
    vtk->renderer->RemoveActor(patch);
  vtk->meshPatches.clear();
  vtk->patchLocators.clear();
}

void removeFeatureEdges(MyVtkData *vtk) {
  for (const auto &actor : vtk->featureEdgeActors)
    vtk->renderer->RemoveActor(actor);
  vtk->featureEdgeActors.clear();
}

void removeBlockPreview(MyVtkData *vtk) {
  for (const auto &prop : vtk->previewProps)
    vtk->renderer->RemoveViewProp(prop);
  vtk->previewProps.clear();
  vtk->previewLabels.clear();
  vtk->previewEdges = nullptr;
  vtk->previewDivisions = nullptr;
  vtk->previewHandles = {};
}

std::vector<double> doubles(const QVariant &list) {
  std::vector<double> values;
  for (const QVariant &value : list.toList())
    values.push_back(value.toDouble());
  return values;
}

void addPreviewProp(MyVtkData *vtk, vtkProp *prop) {
  // Not pickable: clicks reach the geometry inside
  prop->SetPickable(false);
  prop->SetVisibility(vtk->previewVisible);
  vtk->renderer->AddViewProp(prop);
  vtk->previewProps.emplace_back(prop);
}

vtkSmartPointer<vtkActor> previewActor(vtkPolyData *polyData) {
  vtkNew<vtkPolyDataMapper> mapper;
  mapper->SetInputData(polyData);
  mapper->SetScalarModeToUseCellData();
  vtkNew<vtkActor> actor;
  actor->SetMapper(mapper);
  return actor;
}

void addBlockPreview(MyVtkData *vtk, const std::vector<double> (&axes)[3], const QStringList &names) {
  const double min[3] = {axes[0].front(), axes[1].front(), axes[2].front()};
  const double max[3] = {axes[0].back(), axes[1].back(), axes[2].back()};

  // One boundary per side, in its patch type's colour, with the names blockMeshDict gives them
  vtkNew<vtkPoints> corners;
  for (int k = 0; k < 2; ++k)
    for (int corner = 0; corner < 4; ++corner)
      corners->InsertNextPoint(corner == 1 || corner == 2 ? max[0] : min[0], corner >= 2 ? max[1] : min[1],
                               k ? max[2] : min[2]);
  const vtkIdType sides[6][4] = {{0, 4, 7, 3}, {2, 6, 5, 1}, {1, 5, 4, 0},
                                 {3, 7, 6, 2}, {0, 3, 2, 1}, {4, 5, 6, 7}};

  // An arrow on each side moves it. Labels float past the arrow, clear of the
  // side, or geometry touching it would hide them.
  const double diagonal = std::sqrt(vtkMath::Distance2BetweenPoints(min, max));
  const double arrowLength = 0.12 * diagonal;
  const double labelOffset = arrowLength + 0.03 * diagonal;

  vtkNew<vtkCellArray> faces;
  vtkNew<vtkUnsignedCharArray> colors;
  colors->SetNumberOfComponents(3);
  for (int side = 0; side < 6; ++side) {
    faces->InsertNextCell(4, sides[side]);
    const unsigned char *color = patchTypeColor(vtk->patchTypes.value(names.value(side)).toString());
    colors->InsertNextTypedTuple(color ? color : patchTypeColor(QStringLiteral("patch")));

    double center[3];
    for (int axis = 0; axis < 3; ++axis)
      center[axis] = (min[axis] + max[axis]) / 2;
    center[side / 2] = side % 2 ? max[side / 2] + labelOffset : min[side / 2] - labelOffset;
    vtkNew<vtkBillboardTextActor3D> label;
    label->SetInput(names.value(side).toUtf8().constData());
    label->SetPosition(center);
    label->GetTextProperty()->SetFontSize(14);
    label->GetTextProperty()->SetBold(true);
    label->GetTextProperty()->SetJustificationToCentered();
    label->GetTextProperty()->SetColor(viewPalette(vtk).text[0], viewPalette(vtk).text[1], viewPalette(vtk).text[2]);
    addPreviewProp(vtk, label);
    vtk->previewLabels.emplace_back(label);

    double onSide[3];
    for (int axis = 0; axis < 3; ++axis)
      onSide[axis] = (min[axis] + max[axis]) / 2;
    onSide[side / 2] = side % 2 ? max[side / 2] : min[side / 2];
    vtkNew<vtkArrowSource> arrow;
    arrow->SetShaftRadius(0.07);
    arrow->SetTipRadius(0.18);
    arrow->SetTipLength(0.35);
    vtkNew<vtkPolyDataMapper> arrowMapper;
    arrowMapper->SetInputConnection(arrow->GetOutputPort());
    vtkNew<vtkActor> handle;
    handle->SetMapper(arrowMapper);
    handle->SetPosition(onSide);
    handle->SetScale(arrowLength);
    // The source points along +x
    const double orientations[6][3] = {{0, 0, 180}, {0, 0, 0}, {0, 0, -90}, {0, 0, 90}, {0, 90, 0}, {0, -90, 0}};
    handle->SetOrientation(orientations[side][0], orientations[side][1], orientations[side][2]);
    addPreviewProp(vtk, handle);
    handle->SetPickable(true);
    vtk->previewHandles[side] = handle.GetPointer();
    setHandleActive(vtk, side, side == vtk->draggedSide);
  }
  vtkNew<vtkPolyData> facesData;
  facesData->SetPoints(corners);
  facesData->SetPolys(faces);
  facesData->GetCellData()->SetScalars(colors);
  auto facesActor = previewActor(facesData);
  facesActor->GetProperty()->SetOpacity(0.35);
  facesActor->GetProperty()->SetLighting(false);
  addPreviewProp(vtk, facesActor);

  // The block's own edges
  vtkNew<vtkCellArray> edges;
  const vtkIdType edgeEnds[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
                                     {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
  for (const auto &ends : edgeEnds)
    edges->InsertNextCell(2, ends);
  vtkNew<vtkPolyData> edgesData;
  edgesData->SetPoints(corners);
  edgesData->SetLines(edges);
  auto edgesActor = previewActor(edgesData);
  edgesActor->GetProperty()->SetColor(viewPalette(vtk).edges[0], viewPalette(vtk).edges[1], viewPalette(vtk).edges[2]);
  edgesActor->GetProperty()->SetLineWidth(3);
  edgesActor->GetProperty()->SetLighting(false);
  addPreviewProp(vtk, edgesActor);
  vtk->previewEdges = edgesActor;

  // Where the cell divisions meet each side
  vtkNew<vtkPoints> linePoints;
  vtkNew<vtkCellArray> lines;
  for (int normal = 0; normal < 3; ++normal) {
    const int u = (normal + 1) % 3;
    const int v = (normal + 2) % 3;
    for (const double plane : {min[normal], max[normal]}) {
      // Lines running along `along`, one at each division of `across`
      for (const auto &[along, across] : {std::pair(u, v), std::pair(v, u)}) {
        for (const double position : axes[across]) {
          double start[3], end[3];
          start[normal] = end[normal] = plane;
          start[across] = end[across] = position;
          start[along] = min[along];
          end[along] = max[along];
          const vtkIdType ids[2] = {linePoints->InsertNextPoint(start), linePoints->InsertNextPoint(end)};
          lines->InsertNextCell(2, ids);
        }
      }
    }
  }
  vtkNew<vtkPolyData> linesData;
  linesData->SetPoints(linePoints);
  linesData->SetLines(lines);
  auto linesActor = previewActor(linesData);
  linesActor->GetProperty()->SetColor(viewPalette(vtk).divisions[0], viewPalette(vtk).divisions[1], viewPalette(vtk).divisions[2]);
  linesActor->GetProperty()->SetLighting(false);
  addPreviewProp(vtk, linesActor);
  vtk->previewDivisions = linesActor;
}

// The background, grid, preview, and legend in the theme's colours
void applyViewPalette(MyVtkData *vtk) {
  const ViewPalette &palette = viewPalette(vtk);
  vtk->backdrop->SetBackground(palette.bottom[0], palette.bottom[1], palette.bottom[2]);
  vtk->backdrop->SetBackground2(palette.top[0], palette.top[1], palette.top[2]);
  vtk->backdrop->SetGradientBackground(vtk->lightTheme);
  // Rebuilt in the new colour on the next render
  vtk->gridStep = 0;
  for (const auto &label : vtk->previewLabels)
    label->GetTextProperty()->SetColor(palette.text[0], palette.text[1], palette.text[2]);
  if (vtk->previewEdges)
    vtk->previewEdges->GetProperty()->SetColor(palette.edges[0], palette.edges[1], palette.edges[2]);
  if (vtk->previewDivisions)
    vtk->previewDivisions->GetProperty()->SetColor(palette.divisions[0], palette.divisions[1], palette.divisions[2]);
  for (const auto &prop : vtk->resultProps) {
    if (auto *legend = vtkScalarBarActor::SafeDownCast(prop)) {
      legend->GetTitleTextProperty()->SetColor(palette.text[0], palette.text[1], palette.text[2]);
      legend->GetLabelTextProperty()->SetColor(palette.text[0], palette.text[1], palette.text[2]);
    }
  }
}

} // namespace

QQuickVTKItem::vtkUserData
VtkViewport::initializeVTK(vtkRenderWindow *renderWindow) {
  auto vtk = vtkNew<MyVtkData>();

  vtkNew<vtkRenderer> renderer;
  renderer->SetLayer(1);
  renderWindow->AddRenderer(renderer);
  vtk->renderer = renderer;

  vtkNew<vtkRenderer> backdrop;
  backdrop->SetLayer(0);
  backdrop->SetInteractive(false);
  // Otherwise the window is see-through wherever nothing covers it
  backdrop->SetBackgroundAlpha(1.0);
  renderWindow->AddRenderer(backdrop);
  vtk->backdrop = backdrop;

  vtkNew<vtkRenderer> overlay;
  renderWindow->SetNumberOfLayers(3);
  overlay->SetLayer(2);
  overlay->SetInteractive(false);
  overlay->SetPreserveDepthBuffer(false);
  renderWindow->AddRenderer(overlay);
  vtk->overlay = overlay;
  vtk->grid = backdropActor(vtk, 1);
  vtk->axes = backdropActor(vtk, 1.5);
  vtk->lightTheme = m_lightTheme;
  applyViewPalette(vtk);

  // Looking along a diagonal, with z up
  vtkCamera *camera = renderer->GetActiveCamera();
  camera->SetPosition(1, -1, 0.8);
  camera->SetFocalPoint(0, 0, 0);
  camera->SetViewUp(0, 0, 1);
  camera->ParallelProjectionOn();

  vtkNew<vtkCallbackCommand> backdropWatch;
  backdropWatch->SetClientData(vtk.GetPointer());
  backdropWatch->SetCallback([](vtkObject *, unsigned long, void *clientData, void *) {
    auto *data = static_cast<MyVtkData *>(clientData);
    updateBackdrop(data);
    data->backdrop->GetActiveCamera()->DeepCopy(data->renderer->GetActiveCamera());
    data->backdrop->ResetCameraClippingRange();
  });
  backdrop->AddObserver(vtkCommand::StartEvent, backdropWatch);

  vtkNew<vtkCallbackCommand> overlayWatch;
  overlayWatch->SetClientData(vtk.GetPointer());
  overlayWatch->SetCallback([](vtkObject *, unsigned long, void *clientData, void *) {
    auto *data = static_cast<MyVtkData *>(clientData);
    data->overlay->GetActiveCamera()->DeepCopy(data->renderer->GetActiveCamera());
    data->overlay->ResetCameraClippingRange();
  });
  overlay->AddObserver(vtkCommand::StartEvent, overlayWatch);

  // Report the camera after every render, however it was moved
  vtkNew<vtkCallbackCommand> cameraWatch;
  cameraWatch->SetClientData(this);
  cameraWatch->SetCallback([](vtkObject *caller, unsigned long, void *clientData, void *) {
    auto *viewport = static_cast<VtkViewport *>(clientData);
    vtkCamera *camera = static_cast<vtkRenderer *>(caller)->GetActiveCamera();
    double up[3];
    camera->GetViewUp(up);
    const double *direction = camera->GetDirectionOfProjection();
    const QVector3D viewDirection(direction[0], direction[1], direction[2]);
    const QVector3D viewUp(up[0], up[1], up[2]);
    // Through the timer: queued calls to a QQuickVTKItem are not delivered
    QMetaObject::invokeMethod(viewport->m_cameraTimer, [viewport, viewDirection, viewUp] {
      viewport->setCameraOrientation(viewDirection, viewUp);
    }, Qt::QueuedConnection);
  });
  renderer->AddObserver(vtkCommand::EndEvent, cameraWatch);

  // The frame counter: each render's time, and now and then what the scene holds
  vtk->frameStats = m_frameStats;
  vtkNew<vtkCallbackCommand> frameStart;
  frameStart->SetClientData(vtk.GetPointer());
  frameStart->SetCallback([](vtkObject *, unsigned long, void *clientData, void *) {
    static_cast<MyVtkData *>(clientData)->renderStarted = std::chrono::steady_clock::now();
  });
  renderWindow->AddObserver(vtkCommand::StartEvent, frameStart);
  vtkNew<vtkCallbackCommand> frameEnd;
  frameEnd->SetClientData(vtk.GetPointer());
  frameEnd->SetCallback([](vtkObject *, unsigned long, void *clientData, void *) {
    auto *data = static_cast<MyVtkData *>(clientData);
    VtkViewport::FrameStats &stats = *data->frameStats;
    const qint64 ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - data->renderStarted).count();
    stats.frames.fetch_add(1);
    stats.renderNs.fetch_add(ns);
    qint64 slowest = stats.slowestNs.load();
    while (ns > slowest && !stats.slowestNs.compare_exchange_weak(slowest, ns)) {
    }
    if (!stats.countPrimitives.exchange(false))
      return;
    qint64 triangles = 0, lines = 0;
    for (vtkRenderer *renderer : {data->renderer.Get(), data->overlay.Get()}) {
      vtkActorCollection *actors = renderer->GetActors();
      actors->InitTraversal();
      while (vtkActor *actor = actors->GetNextActor()) {
        if (!actor->GetVisibility() || !actor->GetMapper())
          continue;
        actor->GetMapper()->Update();
        auto *polys = vtkPolyData::SafeDownCast(actor->GetMapper()->GetInputDataObject(0, 0));
        if (!polys)
          continue;
        triangles += polys->GetNumberOfPolys() + polys->GetNumberOfStrips();
        lines += polys->GetNumberOfLines();
      }
    }
    stats.triangles = triangles;
    stats.lines = lines;
  });
  renderWindow->AddObserver(vtkCommand::EndEvent, frameEnd);

  vtkNew<MouseInteractorHighLightActor> style;
  style->SetDefaultRenderer(renderer);
  style->Data = vtk.GetPointer();
  style->FaceDragged = [this](int side, double position) { queueDrag(DragKind::Face, side, position); };
  style->LocationDragged = [this](int axis, double position) { queueDrag(DragKind::Location, axis, position); };
  // A region's arrow, or the seed source's, each numbered among its own
  MyVtkData *data = vtk.GetPointer();
  const auto seedHandle = [data](int handle) {
    return handle >= 0 && handle < int(data->regionHandles.size()) && data->regionHandles[size_t(handle)].seed;
  };
  style->RegionDragged = [this, data, seedHandle](int handle, double distance) {
    if (seedHandle(handle))
      queueDrag(DragKind::Seed, data->regionHandles[size_t(handle)].index, distance);
    else
      queueDrag(DragKind::Region, handle, distance);
  };
  style->RegionReleased = [this, seedHandle](int handle) {
    const bool seed = seedHandle(handle);
    // Through the timer, after the drag's last position: queued calls to a QQuickVTKItem
    // are not delivered
    QMetaObject::invokeMethod(m_cameraTimer, [this, seed] {
      if (seed)
        emit seedHandleReleased();
      else
        emit regionHandleReleased();
    }, Qt::QueuedConnection);
  };
  style->PartsSelected = [this](const QString &id, const QStringList &parts) { reportPartSelection(id, parts); };
  vtk->inspection = m_inspection;
  vtk->selectedObjects = m_selectedObjects;
  vtk->reportObjects = [this](const QStringList &selected, int count, int index, const QStringList &isolated) {
    reportObjects(selected, count, index, isolated);
  };
  style->PointPicked = [this](const QString &id, const QVector3D &point, const QVector3D &normal, double diagonal) {
    // Through the timer: queued calls to a QQuickVTKItem are not delivered
    QMetaObject::invokeMethod(m_cameraTimer, [this, id, point, normal, diagonal] {
      emit pointPicked(id, point, normal, diagonal);
    }, Qt::QueuedConnection);
  };
  style->CadDragged = [this](const QString &layer, int handle, double distance) {
    {
      QMutexLocker lock(&m_dragMutex);
      m_cadDragLayer = layer;
    }
    queueDrag(DragKind::Cad, handle, distance);
  };
  style->CadReleased = [this] {
    QMetaObject::invokeMethod(m_cameraTimer, [this] { emit cadHandleReleased(); }, Qt::QueuedConnection);
  };
  style->CadPicked = [this](const QString &layer, const QString &key, const QVector3D &point, const QVector3D &normal) {
    QMetaObject::invokeMethod(m_cameraTimer, [this, layer, key, point, normal] {
      emit cadPicked(layer, key, point, normal);
    }, Qt::QueuedConnection);
  };
  renderWindow->GetInteractor()->SetInteractorStyle(style);

  return vtk;
}

VtkViewport::VtkViewport(QQuickItem *parent) : QQuickVTKItem(parent) {
  // One file at a time is enough to keep the GUI free, and keeps memory down
  m_loadPool.setMaxThreadCount(2);
  m_cameraTimer = new QTimer(this);
  m_cameraTimer->setInterval(16);
  connect(m_cameraTimer, &QTimer::timeout, this,
          &VtkViewport::onCameraTimerTick);
  m_progressTimer = new QTimer(this);
  m_progressTimer->setInterval(200);
  connect(m_progressTimer, &QTimer::timeout, this, &VtkViewport::updateLoadProgress);
  m_statsTimer = new QTimer(this);
  m_statsTimer->setInterval(500);
  connect(m_statsTimer, &QTimer::timeout, this, &VtkViewport::updateStats);
  m_statsSince = QDateTime::currentMSecsSinceEpoch();
}

bool VtkViewport::event(QEvent *event) {
  switch (event->type()) {
  case QEvent::HoverMove: {
    const QPointF position = static_cast<QHoverEvent *>(event)->position();
    if (position == m_lastHover) {
      event->accept();
      return true;
    }
    m_lastHover = position;
    break;
  }
  case QEvent::HoverEnter:
  case QEvent::HoverLeave:
  case QEvent::MouseButtonPress:
  case QEvent::MouseButtonRelease:
  case QEvent::MouseMove:
  case QEvent::Wheel:
    m_lastHover = QPointF(-1e9, -1e9);
    break;
  default:
    break;
  }
  return QQuickVTKItem::event(event);
}

void VtkViewport::setStatsVisible(bool visible) {
  if (visible == m_statsVisible)
    return;
  m_statsVisible = visible;
  emit displayChanged();
  if (visible) {
    m_statsTimer->start();
    update();
  } else {
    m_statsTimer->stop();
  }
}

void VtkViewport::updateStats() {
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  const double seconds = std::max<qint64>(1, now - m_statsSince) / 1000.0;
  m_statsSince = now;
  FrameStats &stats = *m_frameStats;
  const int frames = stats.frames.exchange(0);
  const qint64 renderNs = stats.renderNs.exchange(0);
  const qint64 slowestNs = stats.slowestNs.exchange(0);
  stats.countPrimitives = true;
  QString text = frames > 0 ? QStringLiteral("%1 fps · %2 ms/frame (slowest %3)")
                                  .arg(frames / seconds, 0, 'f', 1)
                                  .arg(renderNs / 1e6 / frames, 0, 'f', 1)
                                  .arg(slowestNs / 1e6, 0, 'f', 1)
                            : QStringLiteral("idle (nothing to draw)");
  if (stats.triangles >= 0)
    text += QStringLiteral("\n%1 triangles · %2 lines").arg(QLocale().toString(qlonglong(stats.triangles.load())),
                                                            QLocale().toString(qlonglong(stats.lines.load())));
  if (text != m_statsText) {
    m_statsText = text;
    emit statsChanged();
  }
}

std::shared_ptr<LoadTask> VtkViewport::startTask(quint64 ticket, const QString &title, qint64 bytes) {
  auto task = std::make_shared<LoadTask>();
  task->title = title;
  task->totalBytes = bytes;
  m_tasks.insert(ticket, task);
  if (!m_progressTimer->isActive())
    m_progressTimer->start();
  updateLoadProgress();
  return task;
}

void VtkViewport::endTask(quint64 ticket) {
  if (m_tasks.remove(ticket) == 0)
    return;
  if (m_tasks.isEmpty())
    m_progressTimer->stop();
  updateLoadProgress();
}

// Every load together, each counting by its files' size, so a large mesh is most of a
// project's opening; a load whose progress cannot be told makes the whole unknown
void VtkViewport::updateLoadProgress() {
  double weighted = 0;
  double weights = 0;
  bool unknown = false;
  QString detail;
  for (const auto &task : std::as_const(m_tasks)) {
    const auto [fraction, step] = task->state();
    const double weight = double(qMax<qint64>(task->totalBytes, 1));
    unknown = unknown || fraction < 0;
    weighted += weight * qMax(0.0, fraction);
    weights += weight;
    detail = step;
  }
  m_loadProgress = m_tasks.isEmpty() ? 0 : unknown ? -1 : weighted / weights;
  if (m_tasks.size() == 1) {
    m_loadTitle = m_tasks.cbegin().value()->title;
    m_loadDetail = detail;
  } else {
    m_loadTitle = m_tasks.isEmpty() ? QString() : tr("Loading %1 files").arg(m_tasks.size());
    m_loadDetail.clear();
  }
  emit loadProgressChanged();
}

VtkViewport::~VtkViewport() {
  // Each load ends by posting to m_cameraTimer, which must outlive it
  m_loadPool.waitForDone();
}

// Called on the render thread for every mouse move of a drag. Qt delivers moves
// faster than a large scene renders, and each move would rebuild the preview and
// render again, so the GUI hears of the newest position once per batch of moves.
void VtkViewport::queueDrag(DragKind kind, int index, double position) {
  const auto pendingOf = [this](DragKind of) -> PendingDrag & {
    return of == DragKind::Location ? m_locationDrag
           : of == DragKind::Region ? m_regionDrag
           : of == DragKind::Seed   ? m_seedDrag
           : of == DragKind::Cad    ? m_cadDrag
                                    : m_faceDrag;
  };
  QMutexLocker lock(&m_dragMutex);
  PendingDrag &drag = pendingOf(kind);
  const bool queued = drag.queued;
  drag = {index, position, true};
  if (queued)
    return;
  // Through the timer: queued calls to a QQuickVTKItem are not delivered
  QMetaObject::invokeMethod(m_cameraTimer, [this, kind, pendingOf] {
    PendingDrag latest;
    QString cadLayer;
    {
      QMutexLocker lock(&m_dragMutex);
      PendingDrag &pending = pendingOf(kind);
      latest = pending;
      pending.queued = false;
      cadLayer = m_cadDragLayer;
    }
    if (kind == DragKind::Location)
      emit locationDragged(latest.index, latest.position);
    else if (kind == DragKind::Region)
      emit regionHandleDragged(latest.index, latest.position);
    else if (kind == DragKind::Seed)
      emit seedHandleDragged(latest.index, latest.position);
    else if (kind == DragKind::Cad)
      emit cadHandleDragged(cadLayer, latest.index, latest.position);
    else
      emit blockFaceDragged(latest.index, latest.position);
  }, Qt::QueuedConnection);
}

void VtkViewport::reportPartSelection(const QString &id, const QStringList &parts) {
  // Through the timer: queued calls to a QQuickVTKItem are not delivered
  QMetaObject::invokeMethod(m_cameraTimer, [this, id, parts] {
    m_selectedStl = id;
    m_selectedParts = parts;
    emit partSelectionChanged();
  }, Qt::QueuedConnection);
}

void VtkViewport::setPartSelectionEnabled(bool enabled) {
  dispatch_async([enabled](vtkRenderWindow *, vtkUserData userData) {
    if (auto *vtk = MyVtkData::SafeDownCast(userData))
      vtk->partSelection = enabled;
  });
  if (!enabled)
    clearPartSelection();
}

void VtkViewport::selectParts(const QString &id, const QStringList &parts) {
  dispatch_async([this, id, parts](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk)
      return;
    vtk->selectedStl = parts.isEmpty() ? QString() : id;
    vtk->selectedParts = QSet<QString>(parts.cbegin(), parts.cend());
    if (vtk->inspection.xray)
      applyInspection(vtk);
    else
      updateEmphasis(vtk);
    renderWindow->Render();
    reportPartSelection(vtk->selectedStl, parts);
  });
}

void VtkViewport::clearPartSelection() {
  selectParts({}, {});
}

void VtkViewport::reportObjects(const QStringList &selected, int count, int index, const QStringList &isolated) {
  // Through the timer: queued calls to a QQuickVTKItem are not delivered
  QMetaObject::invokeMethod(m_cameraTimer, [this, selected, count, index, isolated] {
    m_selectedObjects = selected;
    m_pickCount = count;
    m_pickIndex = index;
    emit objectSelectionChanged();
    if (m_inspection.isolated != isolated) {
      m_inspection.isolated = isolated;
      emit inspectionChanged();
    }
  }, Qt::QueuedConnection);
}

void VtkViewport::sendInspection() {
  const SceneObjects::Inspection inspection = m_inspection;
  dispatch_async([inspection](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk)
      return;
    vtk->inspection = inspection;
    applyInspection(vtk);
    // What was isolated may be gone already
    pruneObjects(vtk);
  });
  emit inspectionChanged();
}

void VtkViewport::selectObjects(const QStringList &keys) {
  QStringList unique;
  for (const QString &key : keys) {
    if (SceneObjects::parse(key).isValid() && !unique.contains(key))
      unique << key;
  }
  m_selectedObjects = unique;
  m_pickCount = 0;
  m_pickIndex = -1;
  emit objectSelectionChanged();
  dispatch_async([unique](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk)
      return;
    vtk->selectedObjects = unique;
    vtk->pickCycle.reset();
    if (vtk->inspection.xray)
      applyInspection(vtk);
    else
      updateEmphasis(vtk);
    pruneObjects(vtk);
  });
}

void VtkViewport::toggleObjectSelected(const QString &key) {
  QStringList keys = m_selectedObjects;
  if (!keys.removeOne(key))
    keys << key;
  selectObjects(keys);
}

void VtkViewport::clearObjectSelection() { selectObjects({}); }

void VtkViewport::isolateObjects(const QStringList &keys) {
  QStringList chosen = keys;
  if (chosen.isEmpty()) {
    chosen = m_selectedObjects;
    for (const QString &part : std::as_const(m_selectedParts))
      chosen << SceneObjects::partKey(m_selectedStl, part);
  }
  if (chosen.isEmpty())
    return;
  m_inspection.isolated = chosen;
  sendInspection();
}

void VtkViewport::endIsolation() {
  if (!m_inspection.isolating())
    return;
  m_inspection.isolated.clear();
  sendInspection();
}

void VtkViewport::setXray(bool on) {
  if (m_inspection.xray == on)
    return;
  m_inspection.xray = on;
  sendInspection();
}

void VtkViewport::setXrayOpacity(double opacity) {
  opacity = std::clamp(opacity, 0.02, 0.6);
  if (m_inspection.ghostOpacity == opacity)
    return;
  m_inspection.ghostOpacity = opacity;
  sendInspection();
}

void VtkViewport::setXrayScope(const QString &scope) {
  if (scope != QLatin1String("others") && scope != QLatin1String("geometry") && scope != QLatin1String("mesh"))
    return;
  if (m_inspection.scope == scope)
    return;
  m_inspection.scope = scope;
  sendInspection();
}

void VtkViewport::setGhostsPickable(bool pickable) {
  if (m_inspection.ghostsPickable == pickable)
    return;
  m_inspection.ghostsPickable = pickable;
  sendInspection();
}

void VtkViewport::focusObjects(const QStringList &keys) {
  QStringList chosen = keys;
  if (chosen.isEmpty()) {
    chosen = m_selectedObjects;
    for (const QString &part : std::as_const(m_selectedParts))
      chosen << SceneObjects::partKey(m_selectedStl, part);
  }
  if (chosen.isEmpty())
    return;
  dispatch_async([this, chosen](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtkBoundingBox reach;
    const auto add = [&reach](const double *bounds, double scale) {
      if (bounds[0] > bounds[1])
        return;
      reach.AddBounds(std::array<double, 6>{bounds[0] * scale, bounds[1] * scale, bounds[2] * scale, bounds[3] * scale,
                                            bounds[4] * scale, bounds[5] * scale}.data());
    };
    for (const QString &key : chosen) {
      const SceneObjects::Key parsed = SceneObjects::parse(key);
      switch (parsed.kind) {
      case SceneObjects::Kind::Stl:
      case SceneObjects::Kind::Part:
        if (vtk->actors.contains(parsed.owner)) {
          const ActorEntry &entry = vtk->actors[parsed.owner];
          QSet<int> parts;
          for (int part = 0; part < entry.partNames.size(); ++part) {
            if (SceneObjects::contains(key, SceneObjects::partKey(parsed.owner, entry.partNames[part])))
              parts.insert(part);
          }
          const vtkSmartPointer<vtkPolyData> data = parsed.kind == SceneObjects::Kind::Stl ? entry.surface : partsOf(entry, parts);
          if (data && data->GetNumberOfPoints() > 0)
            add(data->GetBounds(), 1.0);
        }
        break;
      case SceneObjects::Kind::Cad:
      case SceneObjects::Kind::Body:
        if (const auto *surface = cadSurface(vtk, parsed.owner)) {
          for (size_t index = 0; index < surface->bodies.size(); ++index) {
            const auto &body = surface->bodies[index];
            if (body && body->GetNumberOfPoints() > 0 && SceneObjects::contains(key, SceneObjects::bodyKey(parsed.owner, int(index))))
              add(body->GetBounds(), surface->scale);
          }
        }
        break;
      case SceneObjects::Kind::Region:
      case SceneObjects::Kind::Patch:
        for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it) {
          auto *data = vtkDataSet::SafeDownCast(it.value()->GetMapper()->GetInputDataObject(0, 0));
          if (data && data->GetNumberOfPoints() > 0 && SceneObjects::contains(key, SceneObjects::patchKey(it.key())))
            add(data->GetBounds(), 1.0);
        }
        break;
      default:
        break;
      }
    }
    if (!reach.IsValid())
      return;
    double bounds[6];
    reach.GetBounds(bounds);
    // From where the camera looks now, as Fit does for the whole scene
    vtkCamera *camera = vtk->renderer->GetActiveCamera();
    camera->GetPosition(m_startPos);
    camera->GetFocalPoint(m_startFocal);
    camera->GetViewUp(m_startViewUp);
    m_startScale = camera->GetParallelScale();
    const double *direction = camera->GetDirectionOfProjection();
    const double center[3] = {(bounds[0] + bounds[1]) / 2, (bounds[2] + bounds[3]) / 2, (bounds[4] + bounds[5]) / 2};
    // A flat or tiny thing still gets some room around it
    const double diag = std::max(reach.GetDiagonalLength(), 1e-6);
    const double distance = 3.0 * diag;
    for (int i = 0; i < 3; ++i) {
      m_targetFocal[i] = center[i];
      m_targetPos[i] = center[i] - direction[i] * distance;
      m_targetViewUp[i] = m_startViewUp[i];
    }
    m_targetScale = diag * 0.6;
    m_currentStep = 0;
    QMetaObject::invokeMethod(m_cameraTimer, "start", Qt::QueuedConnection);
  });
}

void VtkViewport::setPartsVisible(const QString &id, const QStringList &parts, bool visible) {
  for (const QString &part : parts) {
    const QString key = id + QLatin1Char('/') + part;
    if (visible)
      m_hiddenParts.remove(key);
    else
      m_hiddenParts.insert(key, true);
  }
  emit hiddenPartsChanged();
  dispatch_async([id, parts, visible](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk)
      return;
    QSet<QString> &hidden = vtk->hiddenParts[id];
    for (const QString &part : parts) {
      if (visible)
        hidden.remove(part);
      else
        hidden.insert(part);
    }
    if (hidden.isEmpty())
      vtk->hiddenParts.remove(id);
    if (!vtk->actors.contains(id))
      return;
    paintParts(vtk, id, vtk->actors[id]);
    applyGeometryDisplay(vtk, vtk->actors[id]);
  });
}

void VtkViewport::setPartGroups(const QVariantMap &groups) {
  dispatch_async([groups](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk)
      return;
    vtk->partGroups = groups;
    for (auto it = vtk->actors.cbegin(); it != vtk->actors.cend(); ++it)
      paintParts(vtk, it.key(), it.value());
    renderWindow->Render();
  });
}

void VtkViewport::setGeometryColors(const QVariantMap &colors) {
  // QML asks again on every change of the project; each dispatch is a frame
  if (colors == m_geometryColors)
    return;
  m_geometryColors = colors;
  dispatch_async([colors](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || vtk->geometryColors == colors)
      return;
    vtk->geometryColors = colors;
    for (auto it = vtk->actors.cbegin(); it != vtk->actors.cend(); ++it)
      paintParts(vtk, it.key(), it.value());
  });
}

void VtkViewport::setRegionColors(const QVariantList &regions) {
  if (regions == m_regionColors)
    return;
  m_regionColors = regions;
  QVariantMap colors;
  QStringList order;
  for (const QVariant &entry : regions) {
    const QVariantMap region = entry.toMap();
    colors.insert(region.value(QStringLiteral("name")).toString(), region.value(QStringLiteral("color")));
    order << region.value(QStringLiteral("name")).toString();
  }
  dispatch_async([this, colors, order](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || (vtk->regionColors == colors && vtk->regionOrder == order))
      return;
    vtk->regionColors = colors;
    vtk->regionOrder = order;
    for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it) {
      setMeshPatchColor(vtk, it.key(), it.value());
      applyMeshDisplay(vtk, it.key(), it.value());
    }
    emit coveredPatchesChanged(coveredInterfaces(vtk));
  });
}

void VtkViewport::setPatchTypes(const QVariantMap &types) {
  dispatch_async([types](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || vtk->patchTypes == types)
      return;
    vtk->patchTypes = types;
    for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it)
      setMeshPatchColor(vtk, it.key(), it.value());
    renderWindow->Render();
  });
}

void VtkViewport::setCameraOrientation(const QVector3D &direction, const QVector3D &up) {
  if (m_viewDirection == direction && m_viewUp == up)
    return;
  m_viewDirection = direction;
  m_viewUp = up;
  emit cameraChanged();
}

void VtkViewport::addActor(const QString &id, vtkSmartPointer<vtkActor> actor) {
  dispatch_async([this, id, actor](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    if (vtk->actors.contains(id)) {
      vtkActor *old = vtk->actors[id].actor;
      removeGeometry(vtk, vtk->actors[id]);
      vtk->actorToId.remove(old);
    }
    vtk->actors[id] = ActorEntry{actor};
    applyGeometryDisplay(vtk, vtk->actors[id]);
    vtk->renderer->AddActor(actor);
    vtk->renderer->ResetCamera();
    vtk->actorToId[actor.Get()] = id;
    renderWindow->Render();
    emit actorListChanged(vtk->actors.keys());
    emit actorBoundsChanged(actorBounds(vtk));
  });
}

void VtkViewport::importStl(const QString &id, const QString &path) {
  QString filePath = path;
  if (filePath.startsWith("file://"))
    filePath = filePath.mid(7);

  if (filePath.isEmpty()) {
    Logger::error(QStringLiteral("STL import failed: empty path for '%1'").arg(id));
    return;
  }
  QFileInfo info(filePath);
  if (!info.exists() || !info.isFile()) {
    Logger::error(QStringLiteral("STL import failed: file does not exist: ") + filePath);
    return;
  }
  Logger::info(QStringLiteral("Importing STL '%1' from %2").arg(id, filePath));
  // What was just imported should be seen, even with a mesh hiding the rest
  setGeometryVisible(true);
  loadStl(id, filePath, true);
}

void VtkViewport::showProjectStl(const QString &path) {
  const QString id = QFileInfo(path).completeBaseName();
  Logger::info(QStringLiteral("Loading STL '%1' from %2").arg(id, path));
  loadStl(id, path, false);
}

// The keys "<id>/<part>" of an STL's hidden parts: moved to another id, or dropped
void moveHiddenParts(QVariantMap &hidden, const QString &id, const QString &newId) {
  QVariantMap moved;
  for (auto it = hidden.cbegin(); it != hidden.cend(); ++it) {
    if (!it.key().startsWith(id + QLatin1Char('/')))
      moved.insert(it.key(), it.value());
    else if (!newId.isEmpty())
      moved.insert(newId + it.key().mid(id.size()), it.value());
  }
  hidden = moved;
}

void VtkViewport::clearActors() {
  for (const quint64 ticket : std::as_const(m_loading))
    endTask(ticket);
  m_loading.clear();
  m_hiddenParts.clear();
  emit hiddenPartsChanged();
  dispatch_async([this](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    for (const auto &entry : vtk->actors)
      removeGeometry(vtk, entry);
    vtk->actors.clear();
    vtk->laterDisplay.clear();
    vtk->hiddenParts.clear();
    vtk->actorToId.clear();
    vtk->selectedStl.clear();
    vtk->selectedParts.clear();
    reportPartSelection({}, {});
    pruneObjects(vtk);
    renderWindow->Render();
    emit actorListChanged(vtk->actors.keys());
    emit actorBoundsChanged(actorBounds(vtk));
  });
}

// Reading a large STL takes a while, so a worker reads it, and only putting it in the
// scene is left for the render thread, which blocks the GUI thread while it runs.
// Loads finish in any order: each id's newest load wins, and clearing, removing, or
// renaming forgets the loads under way (see m_loading).
void VtkViewport::loadStl(const QString &id, const QString &filePath, bool newImport) {
  const quint64 ticket = ++m_nextLoad;
  // An older load of this id is no longer waited for
  if (m_loading.contains(id))
    endTask(m_loading.value(id));
  m_loading[id] = ticket;
  std::shared_ptr<LoadTask> task = startTask(ticket, tr("Loading %1").arg(QFileInfo(filePath).fileName()),
                                             QFileInfo(filePath).size());
  QTimer *receiver = m_cameraTimer;
  m_loadPool.start([this, receiver, filePath, newImport, ticket, task] {
    std::shared_ptr<LoadedStl> loaded = readStlForScene(filePath, *task);
    // Through the timer: queued calls to a QQuickVTKItem are not delivered. The
    // destructor waits for this pool, so the timer is still there.
    QMetaObject::invokeMethod(receiver, [this, filePath, newImport, ticket, loaded] {
      finishStlLoad(ticket, filePath, newImport, loaded);
    }, Qt::QueuedConnection);
  });
}

void VtkViewport::finishStlLoad(quint64 ticket, const QString &filePath, bool newImport,
                                const std::shared_ptr<LoadedStl> &loaded) {
  endTask(ticket);
  const QString id = m_loading.key(ticket);
  if (id.isEmpty())
    return;
  m_loading.remove(id);
  if (!loaded->error.isEmpty()) {
    Logger::error(QStringLiteral("STL import failed: ") + loaded->error);
    return;
  }
  dispatch_async([this, id, filePath, newImport, loaded](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;

    // Editing a file keeps how it was being shown, as does what was asked for it
    // while it was being read
    ActorEntry shown;
    if (vtk->actors.contains(id)) {
      shown = vtk->actors[id];
      vtkActor *old = shown.actor;
      removeGeometry(vtk, shown);
      vtk->actorToId.remove(old);
      vtk->actors.remove(id);
    } else if (vtk->laterDisplay.contains(id)) {
      shown.visible = vtk->laterDisplay[id].first;
      shown.opacity = vtk->laterDisplay[id].second;
    }
    vtk->laterDisplay.remove(id);
    // Its parts may not be the same now: the selected ones it still has stay selected,
    // as a part chosen while the file was being read again (after Split by Angle) is
    if (vtk->selectedStl == id) {
      QStringList kept;
      for (const QString &part : loaded->partNames) {
        if (vtk->selectedParts.contains(part))
          kept << part;
      }
      if (kept.size() != vtk->selectedParts.size()) {
        vtk->selectedParts = QSet<QString>(kept.cbegin(), kept.cend());
        if (kept.isEmpty())
          vtk->selectedStl.clear();
        reportPartSelection(vtk->selectedStl, kept);
      }
    }

    vtkNew<vtkPolyDataMapper> mapper;
    vtkNew<vtkActor> actor;
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(kGeometryColor[0], kGeometryColor[1], kGeometryColor[2]);
    shown.actor = actor.GetPointer();
    setUpParts(vtk, id, shown, *loaded);

    vtkNew<vtkPolyDataMapper> edgesMapper;
    edgesMapper->SetInputData(loaded->edges);
    edgesMapper->ScalarVisibilityOff();
    edgesMapper->SetRelativeCoincidentTopologyLineOffsetParameters(-1, -4);
    shown.edges = vtkSmartPointer<vtkActor>::New();
    shown.edges->SetMapper(edgesMapper);
    shown.edges->SetPickable(false);
    shown.edges->GetProperty()->SetColor(0.05, 0.06, 0.08);
    shown.edges->GetProperty()->SetLighting(false);

    vtk->actors[id] = shown;
    applyGeometryDisplay(vtk, vtk->actors[id]);
    vtk->renderer->AddActor(actor);
    vtk->renderer->AddActor(shown.edges);
    vtk->renderer->ResetCamera();
    vtk->actorToId[actor.GetPointer()] = id;
    // Its parts may differ now; selected ones it no longer has leave the selection
    applyGeometryDisplay(vtk, vtk->actors[id]);
    pruneObjects(vtk);
    // No Render() here: the frame after this one draws it, without the GUI waiting

    const double *b = loaded->bounds;
    Logger::info(QStringLiteral("STL '%1' imported: %2 points, %3 triangles, "
                                "bounds [%4, %5] x [%6, %7] x [%8, %9]")
                     .arg(id)
                     .arg(loaded->points)
                     .arg(loaded->triangles)
                     .arg(b[0]).arg(b[1]).arg(b[2]).arg(b[3]).arg(b[4]).arg(b[5]));

    emit actorListChanged(vtk->actors.keys());
    emit actorBoundsChanged(actorBounds(vtk));
    if (newImport)
      emit stlImported(filePath);
  });
}

void VtkViewport::removeActor(const QString &id) {
  if (m_loading.contains(id))
    endTask(m_loading.take(id));
  moveHiddenParts(m_hiddenParts, id, {});
  emit hiddenPartsChanged();
  dispatch_async([this, id](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (vtk) {
      vtk->laterDisplay.remove(id);
      vtk->hiddenParts.remove(id);
    }
    if (!vtk || !vtk->renderer || !vtk->actors.contains(id))
      return;
    vtkActor *actor = vtk->actors[id].actor;
    removeGeometry(vtk, vtk->actors[id]);
    vtk->actorToId.remove(actor);
    vtk->actors.remove(id);
    if (vtk->selectedStl == id) {
      vtk->selectedStl.clear();
      vtk->selectedParts.clear();
      reportPartSelection({}, {});
    }
    pruneObjects(vtk);
    renderWindow->Render();
    emit actorListChanged(vtk->actors.keys());
    emit actorBoundsChanged(actorBounds(vtk));
  });
}

void VtkViewport::setActorVisible(const QString &id, bool visible) {
  dispatch_async([id, visible](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk)
      return;
    if (!vtk->actors.contains(id)) {
      // It may still be being read
      vtk->laterDisplay.insert(id, {visible, vtk->laterDisplay.value(id, {true, 1.0}).second});
      return;
    }
    vtk->actors[id].visible = visible;
    paintParts(vtk, id, vtk->actors[id]);
    applyGeometryDisplay(vtk, vtk->actors[id]);
    renderWindow->Render();
  });
}

void VtkViewport::setActorOpacity(const QString &id, double opacity) {
  dispatch_async([id, opacity](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk)
      return;
    if (!vtk->actors.contains(id)) {
      // It may still be being read
      vtk->laterDisplay.insert(id, {vtk->laterDisplay.value(id, {true, 1.0}).first, opacity});
      return;
    }
    vtk->actors[id].opacity = opacity;
    applyGeometryDisplay(vtk, vtk->actors[id]);
    renderWindow->Render();
  });
}

void VtkViewport::renameActor(const QString &id, const QString &newId) {
  // A load under way lands under the new name
  if (m_loading.contains(id))
    m_loading.insert(newId, m_loading.take(id));
  moveHiddenParts(m_hiddenParts, id, newId);
  emit hiddenPartsChanged();
  dispatch_async([this, id, newId](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (vtk && vtk->laterDisplay.contains(id))
      vtk->laterDisplay.insert(newId, vtk->laterDisplay.take(id));
    if (!vtk || !vtk->actors.contains(id))
      return;
    vtk->actors[newId] = vtk->actors.take(id);
    vtk->actorToId[vtk->actors[newId].actor.Get()] = newId;
    if (vtk->selectedStl == id) {
      vtk->selectedStl = newId;
      reportPartSelection(newId, vtk->selectedParts.values());
    }
    // Its keys in the selection and isolation follow the new name
    const auto renamed = [&](QStringList &keys) {
      for (QString &key : keys) {
        const SceneObjects::Key parsed = SceneObjects::parse(key);
        if (parsed.owner != id)
          continue;
        if (parsed.kind == SceneObjects::Kind::Stl)
          key = SceneObjects::stlKey(newId);
        else if (parsed.kind == SceneObjects::Kind::Part)
          key = SceneObjects::partKey(newId, parsed.piece);
      }
    };
    renamed(vtk->selectedObjects);
    renamed(vtk->inspection.isolated);
    if (vtk->hiddenParts.contains(id))
      vtk->hiddenParts.insert(newId, vtk->hiddenParts.take(id));
    tellObjects(vtk);
    emit actorListChanged(vtk->actors.keys());
    emit actorBoundsChanged(actorBounds(vtk));
  });
}

void VtkViewport::requestActorList() {
  dispatch_async([this](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk) return;
    emit actorListChanged(vtk->actors.keys());
    emit actorBoundsChanged(actorBounds(vtk));
  });
}

void VtkViewport::loadMesh(const QString &caseDirectory) {
  if (!m_meshVisible) {
    m_meshVisible = true;
    emit displayChanged();
  }
  // A newer mesh replaces one still being read, which then finishes unseen
  endTask(m_meshTicket);
  const quint64 ticket = m_meshTicket = ++m_nextLoad;
  std::shared_ptr<LoadTask> task = startTask(ticket, tr("Loading mesh"), PolyMeshFiles::caseMeshBytes(caseDirectory));
  QTimer *receiver = m_cameraTimer;
  m_loadPool.start([this, receiver, caseDirectory, ticket, task] {
    std::shared_ptr<LoadedMesh> loaded = readMeshForScene(caseDirectory, *task);
    // Through the timer, as for an STL; the destructor waits for this pool
    QMetaObject::invokeMethod(receiver, [this, ticket, loaded] { finishMeshLoad(ticket, loaded); },
                              Qt::QueuedConnection);
  });
}

void VtkViewport::finishMeshLoad(quint64 ticket, const std::shared_ptr<LoadedMesh> &loaded) {
  if (ticket != m_meshTicket || !m_tasks.contains(ticket))
    return;
  endTask(ticket);
  if (!loaded->error.isEmpty()) {
    emit meshLoadFailed(loaded->error);
    return;
  }
  dispatch_async([this, loaded](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    removeMeshPatches(vtk);
    removeBlockPreview(vtk);
    vtk->meshVisible = true;
    vtk->hiddenPatches.clear();
    vtk->preferredInterfaces.clear();

    QVariantList patches;
    for (const LoadedMesh::Patch &patch : loaded->patches) {
      vtkNew<vtkPolyDataMapper> mapper;
      mapper->SetInputData(patch.surface);
      mapper->ScalarVisibilityOff();
      vtkNew<vtkActor> actor;
      actor->SetMapper(mapper);
      // See-through, so geometry inside stays visible; not pickable, so clicks reach
      // that geometry
      actor->SetPickable(false);
      setMeshPatchColor(vtk, patch.name, actor);
      actor->GetProperty()->SetEdgeVisibility(true);
      actor->GetProperty()->SetEdgeColor(0.1, 0.1, 0.1);
      applyMeshDisplay(vtk, patch.name, actor);
      // Results showing keep it hidden until they are cleared
      if (vtk->showingResults)
        actor->SetVisibility(false);
      vtk->renderer->AddActor(actor);
      vtk->meshPatches[patch.name] = actor;
      patches.append(QVariantMap{{QStringLiteral("name"), patch.name},
                                 {QStringLiteral("faces"), patch.surface->GetNumberOfCells()}});
    }
    vtk->renderer->ResetCamera();

    const double *b = loaded->bounds;
    Logger::info(QStringLiteral("Mesh loaded: %1 cells, %2 patches").arg(loaded->cells).arg(patches.size()));
    // Which interfaces are covered, and the patch the Boundary Conditions tab edits, are
    // known only once every patch is in; results showing keep them hidden
    if (!vtk->showingResults) {
      for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it)
        applyMeshDisplay(vtk, it.key(), it.value());
    }
    pruneObjects(vtk);
    emit coveredPatchesChanged(coveredInterfaces(vtk));
    emit meshLoaded({{QStringLiteral("cells"), loaded->cells},
                     {QStringLiteral("bounds"), QVariantList{b[0], b[1], b[2], b[3], b[4], b[5]}},
                     {QStringLiteral("patches"), patches}});
  });
}

void VtkViewport::showFeatureEdges(const QString &caseDirectory, const QStringList &vtmFiles) {
  dispatch_async([caseDirectory, vtmFiles](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    removeFeatureEdges(vtk);
    for (const QString &file : vtmFiles) {
      QVector<VtmPiece> pieces;
      QString error;
      if (!readVtmPieces(file, caseDirectory, &pieces, &error)) {
        Logger::error(QStringLiteral("Cannot show the feature edges: ") + error);
        continue;
      }
      for (const VtmPiece &piece : pieces) {
        if (piece.pointCount() == 0 || piece.cellCount() == 0)
          continue;
        vtkNew<vtkPoints> points;
        points->SetDataTypeToFloat();
        for (int i = 0; i < piece.pointCount(); ++i)
          points->InsertNextPoint(piece.points[3 * i], piece.points[3 * i + 1], piece.points[3 * i + 2]);
        vtkNew<vtkCellArray> cells;
        int start = 0;
        for (const int end : piece.offsets) {
          cells->InsertNextCell(end - start);
          for (int j = start; j < end; ++j)
            cells->InsertCellPoint(piece.connectivity[j]);
          start = end;
        }
        vtkNew<vtkPolyData> polyData;
        polyData->SetPoints(points);
        if (piece.lines)
          polyData->SetLines(cells);
        else
          polyData->SetPolys(cells);
        vtkNew<vtkPolyDataMapper> mapper;
        mapper->SetInputData(polyData);
        mapper->ScalarVisibilityOff();
        vtkNew<vtkActor> actor;
        actor->SetMapper(mapper);
        actor->SetPickable(false);
        // The feature edges stand out from the surfaces they are on
        if (piece.lines) {
          actor->GetProperty()->SetColor(1.0, 0.55, 0.0);
          actor->GetProperty()->SetLineWidth(3);
        } else {
          actor->GetProperty()->SetColor(0.55, 0.6, 0.65);
          actor->GetProperty()->SetOpacity(0.35);
        }
        vtk->renderer->AddActor(actor);
        vtk->featureEdgeActors.push_back(actor);
      }
    }
    renderWindow->Render();
  });
}

void VtkViewport::clearFeatureEdges() {
  dispatch_async([this](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    removeFeatureEdges(vtk);
    renderWindow->Render();
  });
}

void VtkViewport::showResults(const QVariantMap &request) {
  const quint64 ticket = ++m_resultsTicket;
  const ResultsRequest parsed = ResultsRequest::fromVariant(request);
  QTimer *receiver = m_cameraTimer;
  m_loadPool.start([this, receiver, parsed, ticket] {
    auto scene = std::make_shared<ResultsScene>(buildResults(parsed));
    QMetaObject::invokeMethod(receiver, [this, scene, ticket] { finishResults(ticket, scene); }, Qt::QueuedConnection);
  });
}

void VtkViewport::finishResults(quint64 ticket, const std::shared_ptr<ResultsScene> &scene) {
  // A newer request supersedes this one
  if (ticket != m_resultsTicket)
    return;
  if (!scene->error.isEmpty()) {
    emit resultsFailed(scene->error);
    return;
  }
  emit resultsShown(QVariantMap{{QStringLiteral("time"), scene->time},
                                {QStringLiteral("fields"), scene->fields},
                                {QStringLiteral("field"), scene->field},
                                {QStringLiteral("range"), QVariantList{scene->range[0], scene->range[1]}},
                                {QStringLiteral("streamlines"), scene->streamlineCount},
                                {QStringLiteral("streamlinesNote"), scene->streamlinesNote},
                                {QStringLiteral("phaseVolumes"), scene->phaseVolumes},
                                {QStringLiteral("domainVolume"), scene->domainVolume}});
  m_resultsScene = scene;
  drawResults();
}

void VtkViewport::setResultsStyle(const QVariantMap &style) {
  if (style == m_resultsStyle)
    return;
  m_resultsStyle = style;
  drawResults();
}

void VtkViewport::drawResults() {
  const std::shared_ptr<ResultsScene> scene = m_resultsScene;
  if (!scene)
    return;
  const ResultsStyle style = ResultsStyle::from(m_resultsStyle);
  const quint64 ticket = m_resultsTicket;
  dispatch_async([this, scene, style, ticket](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    // Cleared since, or replaced
    if (!vtk || !vtk->renderer || ticket != m_resultsTicket)
      return;
    removeResultProps(vtk);
    const auto &palette = viewPalette(vtk);
    const int *size = vtk->renderer->GetSize();
    const double width = std::max(1, size[0]), height = std::max(1, size[1]);
    const bool vertical = style.orientation != QLatin1String("horizontal");
    // A legend's box in pixels: a vertical one tall and narrow, its labels beside it
    const double boxWidth = vertical ? 150 : std::min(520.0, 0.42 * width);
    const double boxHeight = vertical ? std::min(460.0, 0.62 * height) : 64;
    // One colour table and legend for each field shown, side by side
    std::vector<std::pair<ResultsColour, vtkSmartPointer<vtkLookupTable>>> maps;
    const auto mapOf = [&](const ResultsColour &colour) -> vtkLookupTable * {
      for (const auto &[known, map] : maps) {
        if (known == colour)
          return map;
      }
      auto map = resultsTable(style, colour);
      const int index = int(maps.size());
      maps.emplace_back(colour, map);

      // Where it goes: along the side chosen, each further one stepping away from it
      double x = 0, y = 0;
      const QString &at = style.location;
      if (at == QLatin1String("right"))
        x = width - boxWidth - 16 - index * (vertical ? boxWidth + 10 : 0);
      else if (at == QLatin1String("left"))
        x = style.leftInset + 16 + index * (vertical ? boxWidth + 10 : 0);
      else
        x = (width - boxWidth) / 2 + index * (vertical ? boxWidth + 10 : 0);
      if (at == QLatin1String("bottom"))
        y = 76 + index * (vertical ? 0 : boxHeight + 12);
      else if (at == QLatin1String("top"))
        y = height - boxHeight - 64 - index * (vertical ? 0 : boxHeight + 12);
      else
        y = (height - boxHeight) / 2 - index * (vertical ? 0 : boxHeight + 12);

      if (!colour.categories.isEmpty()) {
        QList<QColor> colours;
        for (int i = 0; i < colour.categories.size(); ++i) {
          double rgba[4];
          map->GetTableValue(i, rgba);
          colours << QColor::fromRgbF(float(rgba[0]), float(rgba[1]), float(rgba[2]));
        }
        for (const auto &prop : categoryLegend(QStringLiteral("Phase"), colour.categories, colours, x, y, boxWidth,
                                               boxHeight, vertical, at == QLatin1String("right"), palette.text)) {
          vtk->renderer->AddViewProp(prop);
          vtk->resultProps.push_back(prop);
        }
        return map;
      }

      vtkNew<vtkScalarBarActor> legend;
      legend->SetLookupTable(map);
      legend->SetMaximumNumberOfColors(map->GetNumberOfTableValues());
      // The field's name, as the catalog has it ("Velocity"), a vector's component after it
      const QVariantMap known = style.titles.value(colour.field).toMap();
      const QString name = known.value(QStringLiteral("label")).toString().isEmpty()
                               ? colour.field
                               : known.value(QStringLiteral("label")).toString();
      const QString title = colour.component < 0 || colour.components < 2
                                ? name
                                : QStringLiteral("%1 %2").arg(name).arg(QStringLiteral("xyz")[qMin(colour.component, 2)]);
      // A horizontal bar's title goes beside it (VTK's sits on its labels)
      legend->SetTitle(vertical ? title.toUtf8().constData() : "");
      const int labels = legendLabels(style, vertical ? boxHeight - 40 : boxWidth, vertical ? 17 : 78);
      legend->SetNumberOfLabels(labels);
      const double span = colour.range[1] - colour.range[0];
      const QString format = style.format == QLatin1String("fixed")
                                 ? AxisLabels::format(std::max(std::abs(colour.range[0]), std::abs(colour.range[1])),
                                                      span / std::max(1, labels - 1))
                                 : scientificFormat(std::max(std::abs(colour.range[0]), std::abs(colour.range[1])),
                                                    span / std::max(1, labels - 1));
      legend->SetLabelFormat(format.toLatin1().constData());
      if (vertical) {
        legend->SetOrientationToVertical();
        legend->SetBarRatio(0.16);
        // Labels away from the view's edge
        if (at == QLatin1String("right"))
          legend->SetTextPositionToPrecedeScalarBar();
        else
          legend->SetTextPositionToSucceedScalarBar();
      } else {
        legend->SetOrientationToHorizontal();
        legend->SetBarRatio(0.35);
      }
      legend->GetPositionCoordinate()->SetCoordinateSystemToNormalizedViewport();
      legend->SetPosition(x / width, y / height);
      legend->SetWidth(boxWidth / width);
      legend->SetHeight(boxHeight / height);
      for (vtkTextProperty *text : {legend->GetTitleTextProperty(), legend->GetLabelTextProperty()}) {
        text->SetColor(palette.text[0], palette.text[1], palette.text[2]);
        text->SetShadow(false);
        text->SetItalic(false);
      }
      legend->GetTitleTextProperty()->SetFontSize(13);
      legend->GetTitleTextProperty()->SetBold(true);
      legend->GetLabelTextProperty()->SetFontSize(11);
      legend->GetLabelTextProperty()->SetBold(false);
      legend->SetUnconstrainedFontSize(true);
      vtk->renderer->AddViewProp(legend);
      vtk->resultProps.push_back(legend);

      const QString unit = known.value(QStringLiteral("unit")).toString();
      if (!vertical) {
        vtkNew<vtkTextActor> text;
        text->SetInput(title.toUtf8().constData());
        text->GetTextProperty()->SetFontSize(13);
        text->GetTextProperty()->SetBold(true);
        text->GetTextProperty()->SetColor(palette.text[0], palette.text[1], palette.text[2]);
        text->GetTextProperty()->SetJustificationToRight();
        text->GetTextProperty()->SetVerticalJustificationToCentered();
        text->SetDisplayPosition(int(x - 8), int(y + boxHeight * 0.17));
        vtk->renderer->AddViewProp(text);
        vtk->resultProps.push_back(text);
      }
      // Its unit under it, in brackets, as Fluent and CFX write it (beside a horizontal one)
      if (!unit.isEmpty()) {
        vtkNew<vtkTextActor> text;
        text->SetInput(QStringLiteral("[%1]").arg(unit).toUtf8().constData());
        text->GetTextProperty()->SetFontSize(12);
        text->GetTextProperty()->SetColor(palette.text[0], palette.text[1], palette.text[2]);
        text->GetTextProperty()->SetVerticalJustificationToTop();
        if (vertical && at == QLatin1String("right")) {
          text->GetTextProperty()->SetJustificationToRight();
          text->SetDisplayPosition(int(x + boxWidth), int(y - 2));
        } else if (vertical) {
          text->SetDisplayPosition(int(x), int(y - 2));
        } else {
          // Beside the bar's high end
          text->GetTextProperty()->SetVerticalJustificationToCentered();
          text->SetDisplayPosition(int(x + boxWidth + 8), int(y + boxHeight * 0.17));
        }
        vtk->renderer->AddViewProp(text);
        vtk->resultProps.push_back(text);
      }
      return map;
    };
    const ResultsColour &patchColour = scene->colour;
    const bool overlays = scene->contour || scene->slice || scene->streamlines || !scene->interfaces.empty();
    const auto add = [&](vtkPolyData *data, const ResultsColour &colour, double opacity, double lineWidth,
                         bool edges = false) {
      if (!data || data->GetNumberOfPoints() == 0)
        return;
      vtkNew<vtkPolyDataMapper> mapper;
      mapper->SetInputData(data);
      vtkNew<vtkActor> actor;
      if (colour.solid) {
        // One colour, no legend
        mapper->ScalarVisibilityOff();
        actor->GetProperty()->SetColor(style.solid[0], style.solid[1], style.solid[2]);
      } else if (!colour.categories.isEmpty()) {
        // Each cell's own category (its main phase), on points of the cell's own
        // (VtkResults' phasePerCell); one solid colour where the data has none (an isosurface)
        if (data->GetPointData()->GetArray(kMainPhaseArray)) {
          mapper->SetScalarModeToUsePointFieldData();
          mapper->SelectColorArray(kMainPhaseArray);
          mapper->SetLookupTable(mapOf(colour));
          mapper->SetUseLookupTableScalarRange(true);
          mapper->ScalarVisibilityOn();
        } else {
          mapper->ScalarVisibilityOff();
          actor->GetProperty()->SetColor(style.solid[0], style.solid[1], style.solid[2]);
        }
      } else {
        const QByteArray field = colour.field.toUtf8();
        mapper->SetScalarModeToUsePointFieldData();
        mapper->SelectColorArray(field.constData());
        mapper->SetLookupTable(mapOf(colour));
        mapper->SetUseLookupTableScalarRange(true);
        // Colours between points from the table, so bands keep sharp edges across a cell
        mapper->InterpolateScalarsBeforeMappingOn();
        mapper->ScalarVisibilityOn();
      }
      actor->SetMapper(mapper);
      actor->SetPickable(false);
      actor->GetProperty()->SetOpacity(opacity);
      if (lineWidth > 0)
        actor->GetProperty()->SetLineWidth(lineWidth);
      if (edges) {
        // Each face's edges: the cells' sizes, and their refinement, at this time
        actor->GetProperty()->EdgeVisibilityOn();
        actor->GetProperty()->SetEdgeColor(0.08, 0.09, 0.11);
        actor->GetProperty()->SetLineWidth(1);
      }
      vtk->renderer->AddActor(actor);
      vtk->resultProps.push_back(actor);
    };
    // The patches see-through when something inside them is shown
    add(scene->surface, patchColour, overlays ? 0.25 : 1.0, 0, style.meshEdges && !overlays);
    add(scene->contour, patchColour, 1.0, 0);
    add(scene->slice, scene->sliceColour, 1.0, 0, style.meshEdges);
    add(scene->streamlines, scene->streamlinesColour, 1.0, 2.0);
    // Each phase's interface in its colour
    for (const auto &[surface, shade] : scene->interfaces) {
      const QColor colour(shade);
      if (!surface || surface->GetNumberOfPoints() == 0)
        continue;
      vtkNew<vtkPolyDataMapper> mapper;
      mapper->SetInputData(surface);
      mapper->ScalarVisibilityOff();
      // In front of the patches it lies on (a 2-D case's front and back faces)
      mapper->SetRelativeCoincidentTopologyLineOffsetParameters(0, -66000);
      mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(0, -66000);
      vtkNew<vtkActor> actor;
      actor->SetMapper(mapper);
      actor->SetPickable(false);
      if (colour.isValid()) {
        actor->GetProperty()->SetColor(colour.redF(), colour.greenF(), colour.blueF());
        // Its boundary's lines (VtkResults), seen where the surface is edge on; unlit, as
        // lines have no normals and came out dark
        actor->GetProperty()->SetLineWidth(3);
        actor->GetProperty()->LightingOff();
      }
      vtk->renderer->AddActor(actor);
      vtk->resultProps.push_back(actor);
    }

    vtk->showingResults = true;
    for (auto &[name, actor] : vtk->meshPatches.toStdMap())
      actor->SetVisibility(false);
  });
}

void VtkViewport::clearResults() {
  ++m_resultsTicket;
  m_resultsScene.reset();
  dispatch_async([this](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    removeResultProps(vtk);
    vtk->showingResults = false;
    // The mesh as it was before
    for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it)
      applyMeshDisplay(vtk, it.key(), it.value());
  });
}

void VtkViewport::showMeshSlice(const QString &caseDirectory, int axis, double fraction) {
  m_sliceRequest = {caseDirectory, axis, fraction};
  m_sliceWanted = true;
  // One cut at a time: a slider asks for one per move, and the newest is cut next
  if (m_sliceRunning)
    return;
  startMeshSlice();
}

void VtkViewport::startMeshSlice() {
  m_sliceRunning = true;
  const SliceRequest request = m_sliceRequest;
  const quint64 ticket = ++m_sliceTicket;
  std::shared_ptr<MeshSlice> slicer = m_meshSlicer;
  QTimer *receiver = m_cameraTimer;
  m_loadPool.start([this, receiver, slicer, request, ticket] {
    auto cut = std::make_shared<MeshSlice::Cut>(slicer->cut(request.caseDirectory, request.axis, request.fraction));
    QMetaObject::invokeMethod(receiver, [this, cut, ticket, request] { finishMeshSlice(ticket, request, cut); },
                              Qt::QueuedConnection);
  });
}

void VtkViewport::finishMeshSlice(quint64 ticket, const SliceRequest &request, const std::shared_ptr<MeshSlice::Cut> &cut) {
  m_sliceRunning = false;
  // Put away meanwhile
  if (!m_sliceWanted)
    return;
  // Put away and asked for again, or a newer place asked for while this one was cut: cut
  // that instead
  if (ticket != m_sliceTicket || m_sliceRequest.caseDirectory != request.caseDirectory ||
      m_sliceRequest.axis != request.axis || m_sliceRequest.fraction != request.fraction) {
    startMeshSlice();
    return;
  }
  emit meshSliceShown(QVariantMap{{QStringLiteral("error"), cut->error},
                                  {QStringLiteral("cells"), qint64(cut->cells)},
                                  {QStringLiteral("at"), cut->at},
                                  {QStringLiteral("axis"), request.axis},
                                  {QStringLiteral("min"), cut->bounds[2 * request.axis]},
                                  {QStringLiteral("max"), cut->bounds[2 * request.axis + 1]}});
  vtkSmartPointer<vtkPolyData> surface = cut->surface;
  dispatch_async([this, surface, ticket](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer || ticket != m_sliceTicket)
      return;
    if (vtk->meshSlice)
      vtk->renderer->RemoveActor(vtk->meshSlice);
    vtk->meshSlice = nullptr;
    if (!surface || surface->GetNumberOfCells() == 0)
      return;
    vtkNew<vtkPolyDataMapper> mapper;
    mapper->SetInputData(surface);
    mapper->ScalarVisibilityOff();
    // Pushed back a little, so its edges are drawn over it rather than through it
    mapper->SetResolveCoincidentTopologyToPolygonOffset();
    vtk->meshSlice = vtkSmartPointer<vtkActor>::New();
    vtk->meshSlice->SetMapper(mapper);
    vtk->meshSlice->SetPickable(false);
    vtkProperty *property = vtk->meshSlice->GetProperty();
    property->SetColor(0.80, 0.84, 0.89);
    property->EdgeVisibilityOn();
    property->SetEdgeColor(0.12, 0.15, 0.20);
    property->SetLineWidth(1);
    property->SetAmbient(0.35);
    property->SetDiffuse(0.65);
    vtk->renderer->AddActor(vtk->meshSlice);
  });
}

void VtkViewport::clearMeshSlice() {
  m_sliceWanted = false;
  ++m_sliceTicket;
  // The cells read, which a large mesh makes large, go too, once no cut uses them
  std::shared_ptr<MeshSlice> slicer = m_meshSlicer;
  m_loadPool.start([slicer] { slicer->forget(); });
  dispatch_async([](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer || !vtk->meshSlice)
      return;
    vtk->renderer->RemoveActor(vtk->meshSlice);
    vtk->meshSlice = nullptr;
  });
}

void VtkViewport::clearMesh() {
  endTask(m_meshTicket);
  dispatch_async([this](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    removeMeshPatches(vtk);
    pruneObjects(vtk);
    renderWindow->Render();
    emit meshUnloaded();
  });
}

void VtkViewport::setBlockPreview(const QVariantMap &divisions) {
  // Only the newest is drawn: a drag asks for one per move. The GUI thread waits
  // while dispatched work runs, so the lambda can read these.
  m_previewDivisions = divisions;
  // Drawn in place of the mesh, as it would replace one already shown
  endTask(m_meshTicket);
  if (m_previewQueued)
    return;
  m_previewQueued = true;
  dispatch_async([this](vtkRenderWindow *, vtkUserData userData) {
    m_previewQueued = false;
    const QVariantMap divisions = m_previewDivisions;
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    const bool hadMesh = !vtk->meshPatches.isEmpty();
    const bool hadPreview = !vtk->previewProps.empty();
    removeMeshPatches(vtk);
    removeBlockPreview(vtk);

    const std::vector<double> axes[3] = {doubles(divisions.value(QStringLiteral("x"))),
                                         doubles(divisions.value(QStringLiteral("y"))),
                                         doubles(divisions.value(QStringLiteral("z")))};
    if (axes[0].size() >= 2 && axes[1].size() >= 2 && axes[2].size() >= 2) {
      addBlockPreview(vtk, axes, divisions.value(QStringLiteral("patches")).toStringList());
      // Leave the camera alone while values are being edited
      if (hadPreview || !vtk->previewVisible)
        vtk->renderer->ResetCameraClippingRange();
      else
        vtk->renderer->ResetCamera();
    }
    // Dispatching schedules the next frame, which renders it
    if (hadMesh)
      emit meshUnloaded();
  });
}

void VtkViewport::setBlockPreviewVisible(bool visible) {
  dispatch_async([visible](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtk->previewVisible = visible;
    for (const auto &prop : vtk->previewProps)
      prop->SetVisibility(visible);
    vtk->renderer->ResetCameraClippingRange();
    renderWindow->Render();
  });
}

void VtkViewport::setSnappyMarkers(const QVariantMap &markers) {
  dispatch_async([markers](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    for (const auto &marker : vtk->snappyMarkers) {
      vtk->renderer->RemoveViewProp(marker);
      vtk->overlay->RemoveViewProp(marker);
    }
    vtk->snappyMarkers.clear();
    vtk->locationHandles = {};
    vtk->locationSphere = nullptr;
    const QString focus = markers.value(QStringLiteral("focus")).toString();
    if (focus != vtk->geometryFocus) {
      vtk->geometryFocus = focus;
      for (const auto &entry : vtk->actors)
        applyGeometryDisplay(vtk, entry);
    }

    // The points, their arrows, and their names in front of the scene; a refinement box in it
    const auto addMarker = [vtk](vtkAlgorithmOutput *port, double red, double green, double blue, bool inFront = true) {
      vtkNew<vtkPolyDataMapper> mapper;
      mapper->SetInputConnection(port);
      vtkNew<vtkActor> actor;
      actor->SetMapper(mapper);
      actor->SetPickable(false);
      actor->GetProperty()->SetColor(red, green, blue);
      (inFront ? vtk->overlay : vtk->renderer)->AddActor(actor);
      vtk->snappyMarkers.emplace_back(actor.GetPointer());
      return actor.GetPointer();
    };

    const std::vector<double> location = doubles(markers.value(QStringLiteral("location")));
    if (location.size() == 3) {
      vtkNew<vtkSphereSource> sphere;
      sphere->SetCenter(location[0], location[1], location[2]);
      sphere->SetRadius(markers.value(QStringLiteral("radius")).toDouble());
      sphere->SetThetaResolution(16);
      sphere->SetPhiResolution(16);
      sphere->Update();
      // A multi-region mesh's points each in their region's colour
      const QColor tint(markers.value(QStringLiteral("locationColor"), QStringLiteral("#e6bf33")).toString());
      vtk->locationSphere = addMarker(sphere->GetOutputPort(), tint.redF(), tint.greenF(), tint.blueF());
      vtk->locationSphere->SetVisibility(vtk->locationSphereVisible);

      // The source points along +x. Rebuilt while dragged, so the style tracks the
      // arrow by its axis.
      const double orientations[3][3] = {{0, 0, 0}, {0, 0, 90}, {0, -90, 0}};
      for (int axis = 0; axis < 3; ++axis) {
        vtkNew<vtkArrowSource> arrow;
        arrow->SetShaftRadius(0.05);
        arrow->SetTipRadius(0.14);
        arrow->SetTipLength(0.3);
        arrow->Update();
        vtkActor *handle = addMarker(arrow->GetOutputPort(), 1, 1, 1);
        handle->SetPosition(location[0], location[1], location[2]);
        handle->SetScale(markers.value(QStringLiteral("arrowLength"), 6 * markers.value(QStringLiteral("radius")).toDouble()).toDouble());
        handle->SetOrientation(orientations[axis][0], orientations[axis][1], orientations[axis][2]);
        handle->SetPickable(true);
        handle->SetVisibility(vtk->locationArrowsVisible);
        vtk->locationHandles[axis] = handle;
        setLocationHandleActive(vtk, axis, axis == vtk->draggedLocationAxis);
      }
    }
    // The other regions' points, and every point's region named beside it
    const double radius = markers.value(QStringLiteral("radius")).toDouble();
    const auto addLabel = [vtk, radius](const std::vector<double> &at, const QString &text, const QColor &tint) {
      vtkNew<vtkBillboardTextActor3D> label;
      label->SetInput(text.toUtf8().constData());
      label->SetPosition(at[0], at[1], at[2] + 2.5 * radius);
      label->GetTextProperty()->SetFontSize(14);
      label->GetTextProperty()->SetBold(true);
      label->GetTextProperty()->SetJustificationToCentered();
      label->GetTextProperty()->SetColor(tint.redF(), tint.greenF(), tint.blueF());
      label->SetPickable(false);
      vtk->overlay->AddActor(label);
      vtk->snappyMarkers.emplace_back(label.GetPointer());
    };
    if (location.size() == 3 && markers.contains(QStringLiteral("locationName")))
      addLabel(location, markers.value(QStringLiteral("locationName")).toString(),
               QColor(markers.value(QStringLiteral("locationColor")).toString()));
    for (const QVariant &entry : markers.value(QStringLiteral("regions")).toList()) {
      const QVariantMap region = entry.toMap();
      const std::vector<double> at = doubles(region.value(QStringLiteral("location")));
      if (at.size() != 3)
        continue;
      const QColor tint(region.value(QStringLiteral("color")).toString());
      vtkNew<vtkSphereSource> sphere;
      sphere->SetCenter(at[0], at[1], at[2]);
      sphere->SetRadius(radius);
      sphere->SetThetaResolution(16);
      sphere->SetPhiResolution(16);
      sphere->Update();
      addMarker(sphere->GetOutputPort(), tint.redF(), tint.greenF(), tint.blueF())->SetVisibility(vtk->locationSphereVisible);
      addLabel(at, region.value(QStringLiteral("name")).toString(), tint);
    }
    const std::vector<double> low = doubles(markers.value(QStringLiteral("regionMin")));
    const std::vector<double> high = doubles(markers.value(QStringLiteral("regionMax")));
    if (low.size() == 3 && high.size() == 3) {
      vtkNew<vtkOutlineSource> box;
      box->SetBounds(low[0], high[0], low[1], high[1], low[2], high[2]);
      box->Update();
      addMarker(box->GetOutputPort(), 0.9, 0.75, 0.2, false)->GetProperty()->SetLineWidth(2);
    }
    vtk->renderer->ResetCameraClippingRange();
    // Dispatching schedules the next frame, which renders it
  });
}

namespace {

// The key a region's STL is read under: its path, size, and time, so an edited file is
// read again
QString regionStlKey(const QString &path) {
  const QFileInfo info(path);
  return QStringLiteral("%1|%2|%3").arg(info.absoluteFilePath()).arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
}

// An arrow from origin along a unit direction, length long: vtkArrowSource points along +x
vtkSmartPointer<vtkTransform> arrowTransform(const double origin[3], const double direction[3], double length) {
  auto transform = vtkSmartPointer<vtkTransform>::New();
  transform->Translate(origin);
  const double x[3] = {1, 0, 0};
  double turn[3];
  vtkMath::Cross(x, direction, turn);
  const double sine = vtkMath::Norm(turn);
  const double cosine = vtkMath::Dot(x, direction);
  if (sine > 1e-9)
    transform->RotateWXYZ(vtkMath::DegreesFromRadians(std::atan2(sine, cosine)), turn);
  else if (cosine < 0)
    transform->RotateWXYZ(180, 0, 0, 1);
  transform->Scale(length, length, length);
  return transform;
}

} // namespace

void VtkViewport::setRegionMarkers(const QVariantList &regions) {
  m_regionMarkers = regions;
  // STLs not read yet are read on a worker, then everything is drawn again
  for (const QVariant &entry : regions) {
    const QString path = entry.toMap().value(QStringLiteral("stl")).toString();
    if (path.isEmpty())
      continue;
    const QString key = regionStlKey(path);
    if (m_regionStls.contains(key))
      continue;
    m_regionStls.insert(key);
    m_loadPool.start([this, path, key] {
      vtkNew<vtkSTLReader> reader;
      reader->SetFileName(path.toLocal8Bit().constData());
      reader->Update();
      auto surface = vtkSmartPointer<vtkPolyData>::New();
      surface->ShallowCopy(reader->GetOutput());
      QMetaObject::invokeMethod(m_cameraTimer, [this, key, surface] {
        dispatch_async([key, surface](vtkRenderWindow *, vtkUserData userData) {
          if (auto *vtk = MyVtkData::SafeDownCast(userData))
            vtk->regionStls.insert(key, surface);
        });
        setRegionMarkers(m_regionMarkers);
      }, Qt::QueuedConnection);
    });
  }

  QVariantList scene = regions;
  for (QVariant &entry : scene) {
    QVariantMap region = entry.toMap();
    const QString path = region.value(QStringLiteral("stl")).toString();
    if (!path.isEmpty())
      region.insert(QStringLiteral("stlKey"), regionStlKey(path));
    entry = region;
  }
  // The seed source last, so the regions' arrows keep their indices
  if (!m_seedMarker.isEmpty()) {
    QVariantMap seed = m_seedMarker;
    seed.insert(QStringLiteral("seed"), true);
    scene.append(seed);
  }
  dispatch_async([scene](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    for (const auto &marker : vtk->regionMarkers)
      vtk->renderer->RemoveActor(marker);
    vtk->regionMarkers.clear();
    vtk->regionHandles.clear();

    // Arrows sized to the mesh and the regions together, so they are seen whichever is larger
    vtkBoundingBox reach;
    for (const auto &patch : vtk->meshPatches)
      reach.AddBounds(patch->GetBounds());
    const auto add = [vtk](vtkPolyData *data, double opacity, bool lit) {
      vtkNew<vtkPolyDataMapper> mapper;
      mapper->SetInputData(data);
      mapper->ScalarVisibilityOff();
      vtkNew<vtkActor> actor;
      actor->SetMapper(mapper);
      actor->SetPickable(false);
      actor->GetProperty()->SetOpacity(opacity);
      actor->GetProperty()->SetLighting(lit);
      vtk->renderer->AddActor(actor);
      vtk->regionMarkers.emplace_back(actor.GetPointer());
      return actor.GetPointer();
    };
    const auto output = [](vtkAlgorithm *source) {
      source->Update();
      auto data = vtkSmartPointer<vtkPolyData>::New();
      data->ShallowCopy(vtkPolyData::SafeDownCast(source->GetOutputDataObject(0)));
      return data;
    };

    struct Drawn {
      vtkActor *shape;
      QVariantMap region;
    };
    std::vector<Drawn> drawn;
    for (const QVariant &entry : scene) {
      const QVariantMap region = entry.toMap();
      const QString type = region.value(QStringLiteral("type")).toString();
      const bool active = region.value(QStringLiteral("active")).toBool();
      vtkSmartPointer<vtkPolyData> shape;
      vtkSmartPointer<vtkTransform> placement;
      if (type == QLatin1String("box")) {
        const std::vector<double> low = doubles(region.value(QStringLiteral("min")));
        const std::vector<double> high = doubles(region.value(QStringLiteral("max")));
        if (low.size() != 3 || high.size() != 3)
          continue;
        vtkNew<vtkCubeSource> box;
        box->SetBounds(low[0], high[0], low[1], high[1], low[2], high[2]);
        shape = output(box);
      } else if (type == QLatin1String("sphere")) {
        const std::vector<double> centre = doubles(region.value(QStringLiteral("centre")));
        if (centre.size() != 3)
          continue;
        vtkNew<vtkSphereSource> sphere;
        sphere->SetCenter(centre[0], centre[1], centre[2]);
        sphere->SetRadius(region.value(QStringLiteral("radius")).toDouble());
        sphere->SetThetaResolution(40);
        sphere->SetPhiResolution(24);
        shape = output(sphere);
      } else if (type == QLatin1String("cylinder")) {
        const std::vector<double> p1 = doubles(region.value(QStringLiteral("p1")));
        const std::vector<double> p2 = doubles(region.value(QStringLiteral("p2")));
        if (p1.size() != 3 || p2.size() != 3)
          continue;
        double along[3] = {p2[0] - p1[0], p2[1] - p1[1], p2[2] - p1[2]};
        const double height = vtkMath::Normalize(along);
        if (!(height > 0))
          continue;
        // vtkCylinderSource stands along +y about the origin
        vtkNew<vtkCylinderSource> cylinder;
        cylinder->SetRadius(region.value(QStringLiteral("radius")).toDouble());
        cylinder->SetHeight(height);
        cylinder->SetResolution(48);
        shape = output(cylinder);
        placement = vtkSmartPointer<vtkTransform>::New();
        placement->Translate(0.5 * (p1[0] + p2[0]), 0.5 * (p1[1] + p2[1]), 0.5 * (p1[2] + p2[2]));
        const double y[3] = {0, 1, 0};
        double turn[3];
        vtkMath::Cross(y, along, turn);
        const double sine = vtkMath::Norm(turn);
        if (sine > 1e-9)
          placement->RotateWXYZ(vtkMath::DegreesFromRadians(std::atan2(sine, vtkMath::Dot(y, along))), turn);
        else if (along[1] < 0)
          placement->RotateWXYZ(180, 1, 0, 0);
      } else if (type == QLatin1String("surface")) {
        shape = vtk->regionStls.value(region.value(QStringLiteral("stlKey")).toString());
        const std::vector<double> centre = doubles(region.value(QStringLiteral("stlCentre")));
        const std::vector<double> move = doubles(region.value(QStringLiteral("translate")));
        if (!shape || centre.size() != 3 || move.size() != 3)
          continue;
        // centre + scale (p - centre) + translate, as the case's copy has it
        const double scale = region.value(QStringLiteral("scale"), 1.0).toDouble();
        placement = vtkSmartPointer<vtkTransform>::New();
        placement->Translate(centre[0] + move[0], centre[1] + move[1], centre[2] + move[2]);
        placement->Scale(scale, scale, scale);
        placement->Translate(-centre[0], -centre[1], -centre[2]);
      } else if (type == QLatin1String("level")) {
        // Everything below a plane: the mesh's bounding box cut there, closed
        const std::vector<double> at = doubles(region.value(QStringLiteral("point")));
        const std::vector<double> up = doubles(region.value(QStringLiteral("normal")));
        if (at.size() != 3 || up.size() != 3 || !reach.IsValid())
          continue;
        double bounds[6];
        reach.GetBounds(bounds);
        vtkNew<vtkCubeSource> box;
        box->SetBounds(bounds);
        vtkNew<vtkPlane> plane;
        plane->SetOrigin(at[0], at[1], at[2]);
        // Kept: the side its normal points to, so down
        plane->SetNormal(-up[0], -up[1], -up[2]);
        vtkNew<vtkPlaneCollection> planes;
        planes->AddItem(plane);
        vtkNew<vtkClipClosedSurface> clip;
        clip->SetInputConnection(box->GetOutputPort());
        clip->SetClippingPlanes(planes);
        shape = output(clip);
        if (shape->GetNumberOfCells() == 0)
          continue;
      } else if (type == QLatin1String("line")) {
        // The streamlines' line of seeds: drawn whole, its ends' balls once the arrows' size is known
        const std::vector<double> p1 = doubles(region.value(QStringLiteral("p1")));
        const std::vector<double> p2 = doubles(region.value(QStringLiteral("p2")));
        if (p1.size() != 3 || p2.size() != 3)
          continue;
        vtkNew<vtkLineSource> segment;
        segment->SetPoint1(p1[0], p1[1], p1[2]);
        segment->SetPoint2(p2[0], p2[1], p2[2]);
        vtkActor *line = add(output(segment), 1.0, false);
        line->GetProperty()->SetColor(0.95, 0.85, 0.3);
        line->GetProperty()->SetLineWidth(3);
        reach.AddPoint(p1[0], p1[1], p1[2]);
        reach.AddPoint(p2[0], p2[1], p2[2]);
        drawn.push_back({line, region});
        continue;
      } else if (type == QLatin1String("rectangle")) {
        // A flat rectangle from its corners
        const QVariantList corners = region.value(QStringLiteral("corners")).toList();
        if (corners.size() != 4)
          continue;
        const std::vector<double> c0 = doubles(corners[0]), c1 = doubles(corners[1]), c3 = doubles(corners[3]);
        if (c0.size() != 3 || c1.size() != 3 || c3.size() != 3)
          continue;
        vtkNew<vtkPlaneSource> plane;
        plane->SetOrigin(c0[0], c0[1], c0[2]);
        plane->SetPoint1(c1[0], c1[1], c1[2]);
        plane->SetPoint2(c3[0], c3[1], c3[2]);
        shape = output(plane);
      } else {
        continue;
      }
      // Each region in its colour (its main phase's, from Initial Conditions), else the
      // active one in cyan and the others muted; the active one more opaque and outlined
      // more strongly
      const QColor own(region.value(QStringLiteral("colour")).toString());
      double rgb[3] = {active ? 0.30 : 0.60, active ? 0.80 : 0.65, active ? 0.95 : 0.75};
      if (own.isValid()) {
        rgb[0] = own.redF();
        rgb[1] = own.greenF();
        rgb[2] = own.blueF();
      }
      vtkActor *actor = add(shape, active ? 0.45 : (own.isValid() ? 0.28 : 0.18), true);
      if (placement)
        actor->SetUserTransform(placement);
      actor->GetProperty()->SetColor(rgb);
      // Its outline, so a see-through shape keeps its edges
      vtkNew<vtkFeatureEdges> edges;
      edges->SetInputData(shape);
      edges->BoundaryEdgesOn();
      edges->FeatureEdgesOn();
      edges->SetFeatureAngle(30);
      edges->ManifoldEdgesOff();
      edges->NonManifoldEdgesOff();
      vtkActor *outline = add(output(edges), active ? 0.9 : 0.5, false);
      if (placement)
        outline->SetUserTransform(placement);
      outline->GetProperty()->SetColor(rgb);
      outline->GetProperty()->SetLineWidth(active ? 3 : 1);
      double bounds[6];
      actor->GetBounds(bounds);
      reach.AddBounds(bounds);
      drawn.push_back({actor, region});
    }
    const double diagonal = reach.IsValid() ? reach.GetDiagonalLength() : 1.0;
    const double arrowLength = 0.12 * (diagonal > 0 ? diagonal : 1.0);

    int seedHandles = 0;
    for (const Drawn &item : drawn) {
      // A line of seeds' start, green, and end, red
      if (item.region.value(QStringLiteral("type")).toString() == QLatin1String("line")) {
        for (int end = 0; end < 2; ++end) {
          const std::vector<double> point = doubles(item.region.value(end == 0 ? QStringLiteral("p1") : QStringLiteral("p2")));
          if (point.size() != 3)
            continue;
          vtkNew<vtkSphereSource> ball;
          ball->SetCenter(point[0], point[1], point[2]);
          ball->SetRadius(0.006 * diagonal);
          ball->SetThetaResolution(16);
          ball->SetPhiResolution(12);
          vtkActor *drawnBall = add(output(ball), 1.0, false);
          if (end == 0)
            drawnBall->GetProperty()->SetColor(0.2, 0.85, 0.3);
          else
            drawnBall->GetProperty()->SetColor(0.95, 0.25, 0.2);
        }
      }
      // A surface's outside point, a yellow ball
      const std::vector<double> outside = doubles(item.region.value(QStringLiteral("outsidePoint")));
      if (outside.size() == 3) {
        vtkNew<vtkSphereSource> ball;
        ball->SetCenter(outside[0], outside[1], outside[2]);
        ball->SetRadius(0.012 * diagonal);
        ball->SetThetaResolution(16);
        ball->SetPhiResolution(12);
        add(output(ball), 1.0, false)->GetProperty()->SetColor(0.95, 0.85, 0.25);
      }
      if (!item.region.value(QStringLiteral("active")).toBool())
        continue;
      vtkNew<vtkArrowSource> source;
      source->SetShaftRadius(0.05);
      source->SetTipRadius(0.14);
      source->SetTipLength(0.3);
      const vtkSmartPointer<vtkPolyData> arrow = output(source);
      for (const QVariant &entry : item.region.value(QStringLiteral("handles")).toList()) {
        const QVariantMap spec = entry.toMap();
        const std::vector<double> origin = doubles(spec.value(QStringLiteral("origin")));
        const std::vector<double> direction = doubles(spec.value(QStringLiteral("direction")));
        if (origin.size() != 3 || direction.size() != 3)
          continue;
        MyVtkData::RegionHandle handle;
        for (int axis = 0; axis < 3; ++axis) {
          handle.origin[axis] = origin[axis];
          handle.direction[axis] = direction[axis];
        }
        handle.length = arrowLength;
        handle.role = spec.value(QStringLiteral("role")).toString();
        handle.seed = item.region.value(QStringLiteral("seed")).toBool();
        handle.index = handle.seed ? seedHandles++ : 0;
        handle.actor = add(arrow, 1.0, true);
        handle.actor->SetUserTransform(arrowTransform(handle.origin, handle.direction, arrowLength));
        handle.actor->SetPickable(true);
        vtk->regionHandles.push_back(handle);
        const int index = int(vtk->regionHandles.size()) - 1;
        setRegionHandleActive(vtk, index, index == vtk->draggedRegionHandle);
      }
    }
    // A drag whose handles are gone has nothing to move
    if (vtk->draggedRegionHandle >= int(vtk->regionHandles.size()))
      vtk->draggedRegionHandle = -1;
    vtk->renderer->ResetCameraClippingRange();
  });
}

void VtkViewport::setSeedSourceMarker(const QVariantMap &source) {
  if (source == m_seedMarker)
    return;
  m_seedMarker = source;
  setRegionMarkers(m_regionMarkers);
}

void VtkViewport::setCadScene(const QString &layer, const std::shared_ptr<const CadScene> &scene) {
  dispatch_async([this, layer, scene](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    MyVtkData::CadLayer &cad = vtk->cadLayers[layer];
    for (const auto &actor : cad.actors)
      vtk->renderer->RemoveActor(actor);
    cad.actors.clear();
    cad.keys.clear();
    cad.surfaces.clear();
    // This layer's handles go; another's stay
    std::vector<MyVtkData::CadHandle> kept;
    for (auto &handle : vtk->cadHandles) {
      if (handle.layer == layer)
        vtk->renderer->RemoveActor(handle.actor);
      else
        kept.push_back(handle);
    }
    if (vtk->draggedCadHandle >= 0 && vtk->draggedCadHandle < int(vtk->cadHandles.size()) &&
        vtk->cadHandles[size_t(vtk->draggedCadHandle)].layer == layer) {
      // The drag goes on with the new arrow of the same index
    } else {
      vtk->draggedCadHandle = -1;
    }
    vtk->cadHandles = kept;
    if (!scene)
      return;

    vtkNew<vtkTransform> scaling;
    scaling->Scale(scene->scale, scene->scale, scene->scale);
    vtkBoundingBox reach;
    for (const CadScene::Item &item : scene->items) {
      if (!item.surface)
        continue;
      // A project item's own copy, to colour body by body; its arrays stay shared
      vtkSmartPointer<vtkPolyData> drawn = item.surface;
      vtkSmartPointer<vtkPolyData> drawnEdges = item.edges;
      if (!item.object.isEmpty()) {
        drawn = vtkSmartPointer<vtkPolyData>::New();
        drawn->ShallowCopy(item.surface);
        if (item.edges) {
          drawnEdges = vtkSmartPointer<vtkPolyData>::New();
          drawnEdges->ShallowCopy(item.edges);
        }
      }
      vtkNew<vtkPolyDataMapper> mapper;
      mapper->SetInputData(drawn);
      mapper->ScalarVisibilityOff();
      vtkNew<vtkActor> actor;
      actor->SetMapper(mapper);
      actor->SetUserTransform(scaling);
      actor->GetProperty()->SetColor(item.color[0], item.color[1], item.color[2]);
      actor->SetPickable(item.pickable);
      actor->SetVisibility(cad.visible);
      vtk->renderer->AddActor(actor);
      cad.actors.emplace_back(actor.GetPointer());
      cad.keys.insert(actor.GetPointer(), item.key);
      double bounds[6];
      actor->GetBounds(bounds);
      reach.AddBounds(bounds);
      MyVtkData::CadLayer::Surface surface;
      surface.actor = actor.GetPointer();
      surface.opacity = item.opacity;
      surface.styled = item.styled;
      if (drawnEdges && drawnEdges->GetNumberOfCells() > 0) {
        vtkNew<vtkPolyDataMapper> lines;
        lines->SetInputData(drawnEdges);
        lines->ScalarVisibilityOff();
        vtkNew<vtkActor> edges;
        edges->SetMapper(lines);
        edges->SetUserTransform(scaling);
        edges->SetPickable(false);
        edges->SetVisibility(cad.visible);
        edges->GetProperty()->SetColor(0.12, 0.13, 0.15);
        edges->GetProperty()->SetLighting(false);
        vtk->renderer->AddActor(edges);
        cad.actors.emplace_back(edges.GetPointer());
        surface.edges = edges.GetPointer();
      }
      if (!item.object.isEmpty()) {
        surface.object = item.object;
        surface.bodies = item.bodies;
        surface.bodyHidden = item.bodyHidden;
        surface.color = item.color;
        surface.scale = scene->scale;
        surface.drawn = drawn;
        surface.drawnEdges = drawnEdges;
      }
      applyCadDisplay(vtk, surface);
      paintCadBodies(vtk, surface, cad.visible);
      cad.surfaces.push_back(surface);
    }
    if (!scene->handles.empty()) {
      const double diagonal = reach.IsValid() ? reach.GetDiagonalLength() : 1.0;
      const double length = 0.08 * (diagonal > 0 ? diagonal : 1.0);
      vtkNew<vtkArrowSource> source;
      source->SetShaftRadius(0.05);
      source->SetTipRadius(0.14);
      source->SetTipLength(0.3);
      source->Update();
      auto arrow = vtkSmartPointer<vtkPolyData>::New();
      arrow->ShallowCopy(source->GetOutput());
      for (const CadScene::Handle &spec : scene->handles) {
        MyVtkData::CadHandle handle;
        handle.layer = layer;
        for (int axis = 0; axis < 3; ++axis) {
          handle.origin[axis] = spec.origin[size_t(axis)];
          handle.direction[axis] = spec.direction[size_t(axis)];
        }
        handle.length = length;
        handle.role = spec.role;
        vtkNew<vtkPolyDataMapper> mapper;
        mapper->SetInputData(arrow);
        vtkNew<vtkActor> actor;
        actor->SetMapper(mapper);
        actor->SetUserTransform(arrowTransform(handle.origin, handle.direction, length));
        actor->SetPickable(true);
        actor->SetVisibility(cad.visible);
        handle.actor = actor.GetPointer();
        vtk->renderer->AddActor(actor);
        vtk->cadHandles.push_back(handle);
        const int index = int(vtk->cadHandles.size()) - 1;
        setCadHandleActive(vtk, index, index == vtk->draggedCadHandle);
      }
    }
    if (vtk->draggedCadHandle >= int(vtk->cadHandles.size()))
      vtk->draggedCadHandle = -1;
    pruneObjects(vtk);
    vtk->renderer->ResetCameraClippingRange();
    if (scene->fit && cad.visible)
      QMetaObject::invokeMethod(m_cameraTimer, [this] { fitView(); }, Qt::QueuedConnection);
  });
}

void VtkViewport::setCadLayerVisible(const QString &layer, bool visible) {
  dispatch_async([layer, visible](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk)
      return;
    MyVtkData::CadLayer &cad = vtk->cadLayers[layer];
    cad.visible = visible;
    for (const auto &actor : cad.actors)
      actor->SetVisibility(visible);
    for (const auto &surface : cad.surfaces)
      paintCadBodies(vtk, surface, visible);
    for (const auto &handle : vtk->cadHandles) {
      if (handle.layer == layer)
        handle.actor->SetVisibility(visible);
    }
    if (!visible && vtk->cadPickLayer == layer)
      vtk->cadPickLayer.clear();
  });
}

void VtkViewport::setCadPicking(const QString &layer) {
  dispatch_async([layer](vtkRenderWindow *, vtkUserData userData) {
    if (auto *vtk = MyVtkData::SafeDownCast(userData))
      vtk->cadPickLayer = layer;
  });
}

void VtkViewport::setHighlightedPatch(const QString &region, const QString &patch) {
  dispatch_async([region, patch](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || (vtk->highlightRegion == region && vtk->highlightPatch == patch))
      return;
    vtk->highlightRegion = region;
    vtk->highlightPatch = patch;
    for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it)
      applyMeshDisplay(vtk, it.key(), it.value());
    for (const auto &entry : vtk->actors)
      applyGeometryDisplay(vtk, entry);
    applyCadDisplay(vtk);
  });
}

void VtkViewport::setMeshFaded(bool faded) {
  dispatch_async([faded](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || vtk->meshFaded == faded)
      return;
    vtk->meshFaded = faded;
    for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it)
      applyMeshDisplay(vtk, it.key(), it.value());
  });
}

void VtkViewport::setPointPicking(const QString &id, int depth) {
  dispatch_async([id, depth](vtkRenderWindow *, vtkUserData userData) {
    if (auto *vtk = MyVtkData::SafeDownCast(userData)) {
      vtk->pointPickStl = id;
      vtk->pickDepth = std::max(1, depth);
    }
  });
}

void VtkViewport::setPickMarkers(const QVariantList &markers, double radius) {
  dispatch_async([markers, radius](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    for (const auto &marker : vtk->pickMarkers)
      vtk->renderer->RemoveActor(marker);
    vtk->pickMarkers.clear();
    for (const QVariant &entry : markers) {
      const QVariantMap marker = entry.toMap();
      const std::vector<double> point = doubles(marker.value(QStringLiteral("point")));
      if (point.size() != 3 || !(radius > 0))
        continue;
      vtkNew<vtkSphereSource> sphere;
      sphere->SetCenter(point[0], point[1], point[2]);
      sphere->SetRadius(radius);
      sphere->SetThetaResolution(16);
      sphere->SetPhiResolution(12);
      vtkNew<vtkPolyDataMapper> mapper;
      mapper->SetInputConnection(sphere->GetOutputPort());
      vtkNew<vtkActor> actor;
      actor->SetMapper(mapper);
      actor->SetPickable(false);
      // The seed in green, rims in red, and the point inside the fluid in yellow
      const QString kind = marker.value(QStringLiteral("kind")).toString();
      if (kind == QLatin1String("seed"))
        actor->GetProperty()->SetColor(0.2, 0.85, 0.3);
      else if (kind == QLatin1String("location"))
        actor->GetProperty()->SetColor(0.9, 0.75, 0.2);
      else
        actor->GetProperty()->SetColor(0.95, 0.25, 0.2);
      actor->GetProperty()->SetLighting(false);
      vtk->renderer->AddActor(actor);
      vtk->pickMarkers.emplace_back(actor.GetPointer());
    }
    vtk->renderer->ResetCameraClippingRange();
    renderWindow->Render();
  });
}

void VtkViewport::setGeometryFaded(bool faded) {
  dispatch_async([faded](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtk->geometryFaded = faded;
    for (auto it = vtk->actors.cbegin(); it != vtk->actors.cend(); ++it) {
      paintParts(vtk, it.key(), it.value());
      applyGeometryDisplay(vtk, it.value());
    }
    renderWindow->Render();
  });
}

void VtkViewport::setGeometryHidden(bool hidden) {
  dispatch_async([hidden](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer || vtk->geometryHidden == hidden)
      return;
    vtk->geometryHidden = hidden;
    for (auto it = vtk->actors.cbegin(); it != vtk->actors.cend(); ++it) {
      paintParts(vtk, it.key(), it.value());
      applyGeometryDisplay(vtk, it.value());
    }
    vtk->renderer->ResetCameraClippingRange();
  });
}

void VtkViewport::setLocationArrowsVisible(bool visible) {
  dispatch_async([visible](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtk->locationArrowsVisible = visible;
    for (const auto &handle : vtk->locationHandles) {
      if (handle)
        handle->SetVisibility(visible);
    }
    renderWindow->Render();
  });
}

void VtkViewport::setLocationSphereVisible(bool visible) {
  dispatch_async([visible](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk)
      return;
    vtk->locationSphereVisible = visible;
    if (vtk->locationSphere)
      vtk->locationSphere->SetVisibility(visible);
  });
}

void VtkViewport::setMeshPatchVisible(const QString &patch, bool visible, bool prefer) {
  dispatch_async([this, patch, visible, prefer](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->meshPatches.contains(patch))
      return;
    if (visible) {
      vtk->hiddenPatches.remove(patch);
      // An interface shown by its eye is drawn instead of the other side
      if (prefer) {
        vtk->preferredInterfaces.insert(patch);
        vtk->preferredInterfaces.remove(interfaceTwin(vtk, patch));
      }
    } else {
      vtk->hiddenPatches.insert(patch);
      vtk->preferredInterfaces.remove(patch);
    }
    applyMeshDisplay(vtk, patch, vtk->meshPatches[patch]);
    if (const QString twin = interfaceTwin(vtk, patch); !twin.isEmpty())
      applyMeshDisplay(vtk, twin, vtk->meshPatches[twin]);
    renderWindow->Render();
    emit coveredPatchesChanged(coveredInterfaces(vtk));
  });
}

void VtkViewport::setMouseMode(const QString &mode) {
  m_mouseMode = mode;
  emit displayChanged();
  dispatch_async([mode](vtkRenderWindow *, vtkUserData userData) {
    if (auto *vtk = MyVtkData::SafeDownCast(userData))
      vtk->mouseMode = mode;
  });
}

void VtkViewport::setGridVisible(bool visible) {
  m_gridVisible = visible;
  emit displayChanged();
  dispatch_async([visible](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->grid)
      return;
    vtk->grid->SetVisibility(visible);
    renderWindow->Render();
  });
}

void VtkViewport::setLightTheme(bool light) {
  if (light == m_lightTheme)
    return;
  m_lightTheme = light;
  dispatch_async([light](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->backdrop)
      return;
    vtk->lightTheme = light;
    applyViewPalette(vtk);
  });
}

void VtkViewport::setOrthographic(bool orthographic) {
  m_orthographic = orthographic;
  emit displayChanged();
  dispatch_async([orthographic](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtkCamera *camera = vtk->renderer->GetActiveCamera();
    const double slope = std::tan(vtkMath::RadiansFromDegrees(camera->GetViewAngle() / 2));
    if (orthographic) {
      camera->SetParallelScale(camera->GetDistance() * slope);
    } else {
      // Far enough away that the same scene fills the same height
      camera->SetDistance(camera->GetParallelScale() / slope);
    }
    camera->SetParallelProjection(orthographic);
    vtk->renderer->ResetCameraClippingRange();
    renderWindow->Render();
  });
}

void VtkViewport::setGeometryVisible(bool visible) {
  if (m_geometryVisible == visible)
    return;
  m_geometryVisible = visible;
  emit displayChanged();
  dispatch_async([visible](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtk->geometryVisible = visible;
    for (auto it = vtk->actors.cbegin(); it != vtk->actors.cend(); ++it) {
      paintParts(vtk, it.key(), it.value());
      applyGeometryDisplay(vtk, it.value());
    }
    applyCadDisplay(vtk);
    vtk->renderer->ResetCameraClippingRange();
    renderWindow->Render();
  });
}

void VtkViewport::setMeshVisible(bool visible) {
  if (m_meshVisible == visible)
    return;
  m_meshVisible = visible;
  emit displayChanged();
  dispatch_async([visible](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtk->meshVisible = visible;
    for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it)
      applyMeshDisplay(vtk, it.key(), it.value());
    vtk->renderer->ResetCameraClippingRange();
    renderWindow->Render();
  });
}

void VtkViewport::setGeometryStyle(const QString &style) {
  m_geometryStyle = style;
  emit displayChanged();
  dispatch_async([style](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtk->geometryStyle = style;
    for (const auto &entry : vtk->actors)
      applyGeometryDisplay(vtk, entry);
    applyCadDisplay(vtk);
    renderWindow->Render();
  });
}

void VtkViewport::setSeeThroughOpacity(double opacity) {
  opacity = std::clamp(opacity, 0.02, 1.0);
  if (opacity == m_seeThroughOpacity)
    return;
  m_seeThroughOpacity = opacity;
  emit displayChanged();
  dispatch_async([opacity](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtk->seeThroughOpacity = opacity;
    for (const auto &entry : vtk->actors)
      applyGeometryDisplay(vtk, entry);
    for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it)
      applyMeshDisplay(vtk, it.key(), it.value());
    applyCadDisplay(vtk);
  });
}

void VtkViewport::setMeshStyle(const QString &style) {
  m_meshStyle = style;
  emit displayChanged();
  dispatch_async([style](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtk->meshStyle = style;
    for (auto it = vtk->meshPatches.cbegin(); it != vtk->meshPatches.cend(); ++it)
      applyMeshDisplay(vtk, it.key(), it.value());
    renderWindow->Render();
  });
}

void VtkViewport::animateCameraTo(const double targetPos[3],
                                  const double targetFocal[3],
                                  const double targetViewUp[3],
                                  double targetScale) {
  for (int i = 0; i < 3; ++i) {
    m_targetPos[i] = targetPos[i];
    m_targetFocal[i] = targetFocal[i];
    m_targetViewUp[i] = targetViewUp[i];
  }
  m_targetScale = targetScale;
  m_currentStep = 0;

  dispatch_async([this](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    auto *camera = vtk->renderer->GetActiveCamera();
    camera->GetPosition(m_startPos);
    camera->GetFocalPoint(m_startFocal);
    camera->GetViewUp(m_startViewUp);
    m_startScale = camera->GetParallelScale();
    QMetaObject::invokeMethod(m_cameraTimer, "start", Qt::QueuedConnection);
  });
}

void VtkViewport::setStandardView(double posX, double posY, double posZ,
                                  double upX, double upY, double upZ) {
  dispatch_async([this, posX, posY, posZ, upX, upY, upZ](vtkRenderWindow *,
                                                         vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;

    double bounds[6] = {};
    vtk->renderer->ComputeVisiblePropBounds(bounds);
    auto *camera = vtk->renderer->GetActiveCamera();
    camera->GetPosition(m_startPos);
    camera->GetFocalPoint(m_startFocal);
    camera->GetViewUp(m_startViewUp);
    m_startScale = camera->GetParallelScale();

    double center[3] = {(bounds[0] + bounds[1]) * 0.5,
                        (bounds[2] + bounds[3]) * 0.5,
                        (bounds[4] + bounds[5]) * 0.5};
    const double diag = std::sqrt(std::pow(bounds[1] - bounds[0], 2) + std::pow(bounds[3] - bounds[2], 2) +
                                  std::pow(bounds[5] - bounds[4], 2));
    double distance = 3.0 * diag;

    for (int i = 0; i < 3; ++i) {
      double axis[3] = {posX, posY, posZ};
      m_targetPos[i] = center[i] + axis[i] * distance;
      m_targetFocal[i] = center[i];
    }
    m_targetViewUp[0] = upX;
    m_targetViewUp[1] = upY;
    m_targetViewUp[2] = upZ;
    m_targetScale = diag * 0.6;
    m_currentStep = 0;

    QMetaObject::invokeMethod(m_cameraTimer, "start", Qt::QueuedConnection);
  });
}

void VtkViewport::setCameraView(const QString &view) {
  if (view == "home")
    setStandardView(0.625, -0.625, 0.5, 0, 0, 1);
  else if (view == "front")
    setStandardView(0, -1, 0, 0, 0, 1);
  else if (view == "back")
    setStandardView(0, 1, 0, 0, 0, 1);
  else if (view == "left")
    setStandardView(-1, 0, 0, 0, 0, 1);
  else if (view == "right")
    setStandardView(1, 0, 0, 0, 0, 1);
  else if (view == "top")
    setStandardView(0, 0, 1, 0, 1, 0);
  else if (view == "bottom")
    setStandardView(0, 0, -1, 0, 1, 0);
}

void VtkViewport::viewFrom(const QVector3D &axis) {
  if (axis.isNull())
    return;
  const QVector3D side = axis.normalized();
  // The same up directions as the camera presets
  const QVector3D up = std::abs(side.z()) > 0.9f ? QVector3D(0, 1, 0) : QVector3D(0, 0, 1);
  setStandardView(side.x(), side.y(), side.z(), up.x(), up.y(), up.z());
}

void VtkViewport::fitView() {
  dispatch_async([this](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtkCamera *camera = vtk->renderer->GetActiveCamera();
    const double *direction = camera->GetDirectionOfProjection();
    double up[3];
    camera->GetViewUp(up);
    setStandardView(-direction[0], -direction[1], -direction[2], up[0], up[1], up[2]);
  });
}

void VtkViewport::onCameraTimerTick() {
  m_currentStep++;
  if (m_currentStep > m_animationSteps) {
    m_cameraTimer->stop();
    return;
  }

  double t = static_cast<double>(m_currentStep) / m_animationSteps;
  t = t * t * (3.0 - 2.0 * t);

  // Turn the camera around the focal point rather than move it in a straight
  // line, which passes through the focal point on the way to the opposite side
  double startFrame[3][3], targetFrame[3][3], frame[3][3];
  cameraFrame(m_startPos, m_startFocal, m_startViewUp, startFrame);
  cameraFrame(m_targetPos, m_targetFocal, m_targetViewUp, targetFrame);
  interpolateFrames(startFrame, targetFrame, t, frame);

  const double startDistance = std::sqrt(vtkMath::Distance2BetweenPoints(m_startPos, m_startFocal));
  const double targetDistance = std::sqrt(vtkMath::Distance2BetweenPoints(m_targetPos, m_targetFocal));
  const double distance = startDistance + t * (targetDistance - startDistance);

  double pos[3], focal[3], viewUp[3];
  for (int i = 0; i < 3; ++i) {
    focal[i] = m_startFocal[i] + t * (m_targetFocal[i] - m_startFocal[i]);
    pos[i] = focal[i] + distance * frame[2][i];
    viewUp[i] = frame[1][i];
  }
  double scale = m_startScale + t * (m_targetScale - m_startScale);

  std::array<double, 3> aPos{pos[0], pos[1], pos[2]};
  std::array<double, 3> aFocal{focal[0], focal[1], focal[2]};
  std::array<double, 3> aViewUp{viewUp[0], viewUp[1], viewUp[2]};

  dispatch_async([aPos, aFocal, aViewUp, scale](vtkRenderWindow *renderWindow,
                                                vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    auto *camera = vtk->renderer->GetActiveCamera();
    camera->SetPosition(aPos[0], aPos[1], aPos[2]);
    camera->SetFocalPoint(aFocal[0], aFocal[1], aFocal[2]);
    camera->SetViewUp(aViewUp[0], aViewUp[1], aViewUp[2]);
    camera->SetParallelScale(scale);
    vtk->renderer->ResetCameraClippingRange();
    renderWindow->Render();
  });
}
