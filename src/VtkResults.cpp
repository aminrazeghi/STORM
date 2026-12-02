#include "VtkResults.h"

#include "cfdengine/ResultsView.h"

#include <QDir>
#include <QFile>

#include <vtkAppendFilter.h>
#include <vtkAppendPolyData.h>
#include <vtkCompositeDataSet.h>
#include <vtkContourFilter.h>
#include <vtkPlaneCutter.h>
#include <vtkDataArray.h>
#include <vtkDoubleArray.h>
#include <vtkInformation.h>
#include <vtkLineSource.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkOpenFOAMReader.h>
#include <vtkPOpenFOAMReader.h>
#include <vtkPlane.h>
#include <vtkPointData.h>
#include <vtkStreamTracer.h>
#include <vtkUnstructuredGrid.h>

#include <cmath>

namespace {

std::array<double, 3> vector(const QVariant &value, const std::array<double, 3> &fallback) {
  const QVariantList list = value.toList();
  if (list.size() != 3)
    return fallback;
  return {list[0].toDouble(), list[1].toDouble(), list[2].toDouble()};
}

vtkSmartPointer<vtkPolyData> copyOf(vtkPolyData *data) {
  auto copy = vtkSmartPointer<vtkPolyData>::New();
  if (data)
    copy->DeepCopy(data);
  return copy;
}

// A scalar to contour: the field itself, or a vector's magnitude added beside it
QString scalarOf(vtkUnstructuredGrid *grid, const QString &field) {
  vtkDataArray *array = grid->GetPointData()->GetArray(field.toUtf8().constData());
  if (!array || array->GetNumberOfComponents() == 1)
    return field;
  const QString name = field + QStringLiteral("_magnitude");
  if (!grid->GetPointData()->GetArray(name.toUtf8().constData())) {
    vtkNew<vtkDoubleArray> magnitude;
    magnitude->SetName(name.toUtf8().constData());
    magnitude->SetNumberOfTuples(array->GetNumberOfTuples());
    for (vtkIdType i = 0; i < array->GetNumberOfTuples(); ++i) {
      double sum = 0;
      for (int c = 0; c < array->GetNumberOfComponents(); ++c)
        sum += array->GetComponent(i, c) * array->GetComponent(i, c);
      magnitude->SetValue(i, std::sqrt(sum));
    }
    grid->GetPointData()->AddArray(magnitude);
  }
  return name;
}

} // namespace

ResultsRequest ResultsRequest::fromVariant(const QVariantMap &map) {
  ResultsRequest request;
  request.caseDirectory = map.value(QStringLiteral("caseDirectory")).toString();
  request.time = map.value(QStringLiteral("time"), -1).toDouble();
  request.field = map.value(QStringLiteral("field"), QStringLiteral("p")).toString();
  request.component = map.value(QStringLiteral("component"), -1).toInt();
  const QVariantList range = map.value(QStringLiteral("range")).toList();
  if (range.size() == 2 && range[0].toDouble() < range[1].toDouble()) {
    request.fixedRange = true;
    request.range = {range[0].toDouble(), range[1].toDouble()};
  }
  request.surface = map.value(QStringLiteral("surface"), true).toBool();
  const QVariantMap contour = map.value(QStringLiteral("contour")).toMap();
  if (!contour.isEmpty()) {
    request.contour = true;
    request.contourField = contour.value(QStringLiteral("field"), request.field).toString();
    for (const QVariant &value : contour.value(QStringLiteral("values")).toList())
      request.contourValues << value.toDouble();
    request.contour = !request.contourValues.isEmpty();
  }
  const QVariantMap slice = map.value(QStringLiteral("slice")).toMap();
  if (!slice.isEmpty()) {
    request.slice = true;
    request.sliceOrigin = vector(slice.value(QStringLiteral("origin")), request.sliceOrigin);
    request.sliceNormal = vector(slice.value(QStringLiteral("normal")), request.sliceNormal);
    request.sliceColour = slice.value(QStringLiteral("colour")).toString();
  }
  const QVariantMap streamlines = map.value(QStringLiteral("streamlines")).toMap();
  if (!streamlines.isEmpty()) {
    request.streamlines = true;
    request.seedFrom = vector(streamlines.value(QStringLiteral("from")), request.seedFrom);
    request.seedTo = vector(streamlines.value(QStringLiteral("to")), request.seedTo);
    request.seeds = qBound(1, streamlines.value(QStringLiteral("seeds"), 20).toInt(), 500);
    request.streamlinesColour = streamlines.value(QStringLiteral("colour")).toString();
  }
  return request;
}

ResultsScene buildResults(const ResultsRequest &request) {
  ResultsScene scene;
  const QDir directory(request.caseDirectory);
  const QString marker = directory.filePath(QStringLiteral("case.foam"));
  if (!QFile::exists(marker)) {
    scene.error = QStringLiteral("No case to read: missing ") + marker;
    return scene;
  }
  // As the times listed are: processor*/ until reconstructed, though the mesh blockMesh made
  // stays in constant/ with time 0 alone
  const bool decomposed = ResultsView::readsDecomposed(request.caseDirectory) &&
                          directory.exists(QStringLiteral("processor0/constant/polyMesh/boundary"));
  vtkSmartPointer<vtkOpenFOAMReader> reader;
  if (decomposed) {
    auto parallel = vtkSmartPointer<vtkPOpenFOAMReader>::New();
    parallel->SetCaseType(vtkPOpenFOAMReader::DECOMPOSED_CASE);
    reader = parallel;
  } else {
    reader = vtkSmartPointer<vtkOpenFOAMReader>::New();
  }
  reader->SetFileName(QFile::encodeName(marker).constData());
  // Point data too: contours, slices, and streamlines interpolate between cells
  reader->SetCreateCellToPoint(1);
  reader->UpdateInformation();
  reader->EnableAllCellArrays();
  // A case split into regions is read region by region (the whole mesh in constant/polyMesh
  // has no fields of its own)
  bool regions = false;
  for (int i = 0; i < reader->GetNumberOfPatchArrays(); ++i)
    regions = regions || QLatin1String(reader->GetPatchArrayName(i)).startsWith(QLatin1Char('/'));
  if (regions) {
    reader->DisableAllPatchArrays();
    for (int i = 0; i < reader->GetNumberOfPatchArrays(); ++i) {
      const QString array = QString::fromUtf8(reader->GetPatchArrayName(i));
      const QString kind = array.section(QLatin1Char('/'), 2, 2);
      if (array.startsWith(QLatin1Char('/')) && (kind == QLatin1String("patch") || kind == QLatin1String("internalMesh")))
        reader->SetPatchArrayStatus(reader->GetPatchArrayName(i), 1);
    }
  } else {
    reader->EnableAllPatchArrays();
  }

  // The saved time nearest the one asked for, the latest by default
  vtkDoubleArray *times = reader->GetTimeValues();
  double time = 0;
  if (times && times->GetNumberOfTuples() > 0) {
    time = times->GetValue(times->GetNumberOfTuples() - 1);
    if (request.time >= 0) {
      for (vtkIdType i = 0; i < times->GetNumberOfTuples(); ++i) {
        if (std::abs(times->GetValue(i) - request.time) < std::abs(time - request.time))
          time = times->GetValue(i);
      }
    }
  }
  reader->UpdateTimeStep(time);
  scene.time = time;

  vtkMultiBlockDataSet *output = reader->GetOutput();
  // Each region's cells and patches: the case's own, or each region's of a split case
  struct RegionData {
    vtkUnstructuredGrid *internal = nullptr;
    std::vector<vtkPolyData *> patches;
  };
  std::vector<RegionData> found;
  const auto collect = [](vtkMultiBlockDataSet *blocks, RegionData &data) {
    for (unsigned int i = 0; blocks && i < blocks->GetNumberOfBlocks(); ++i) {
      const char *name = blocks->GetMetaData(i)->Get(vtkCompositeDataSet::NAME());
      if (name && QLatin1String(name) == QLatin1String("internalMesh")) {
        data.internal = vtkUnstructuredGrid::SafeDownCast(blocks->GetBlock(i));
      } else if (name && QLatin1String(name) == QLatin1String("boundary")) {
        auto *patchBlocks = vtkMultiBlockDataSet::SafeDownCast(blocks->GetBlock(i));
        for (unsigned int j = 0; patchBlocks && j < patchBlocks->GetNumberOfBlocks(); ++j) {
          auto *patch = vtkPolyData::SafeDownCast(patchBlocks->GetBlock(j));
          const char *patchName = patchBlocks->GetMetaData(j)->Get(vtkCompositeDataSet::NAME());
          if (!patch || patch->GetNumberOfCells() == 0 || (patchName && QLatin1String(patchName).startsWith(QLatin1String("procBoundary"))))
            continue;
          data.patches.push_back(patch);
        }
      }
    }
  };
  if (regions) {
    for (unsigned int i = 0; output && i < output->GetNumberOfBlocks(); ++i) {
      const char *name = output->GetMetaData(i)->Get(vtkCompositeDataSet::NAME());
      if (name && QLatin1String(name) == QLatin1String("defaultRegion"))
        continue;
      RegionData data;
      collect(vtkMultiBlockDataSet::SafeDownCast(output->GetBlock(i)), data);
      if (data.internal && data.internal->GetNumberOfCells() > 0)
        found.push_back(data);
    }
  } else {
    RegionData data;
    collect(output, data);
    if (data.internal && data.internal->GetNumberOfCells() > 0)
      found.push_back(data);
  }
  if (found.empty()) {
    scene.error = QStringLiteral("The case has no mesh to show results on.");
    return scene;
  }

  // Every field of any region, with its range at this time over the regions that have it
  QStringList fieldOrder;
  QMap<QString, QVariantMap> fieldInfo;
  for (const RegionData &data : found) {
    vtkPointData *regionPoints = data.internal->GetPointData();
    for (int i = 0; i < regionPoints->GetNumberOfArrays(); ++i) {
      vtkDataArray *array = regionPoints->GetArray(i);
      if (!array || !array->GetName())
        continue;
      const QString name = QString::fromUtf8(array->GetName());
      double range[2];
      array->GetRange(range, array->GetNumberOfComponents() > 1 ? -1 : 0);
      if (!fieldInfo.contains(name)) {
        fieldOrder << name;
        fieldInfo.insert(name, QVariantMap{{QStringLiteral("name"), name},
                                           {QStringLiteral("components"), array->GetNumberOfComponents()},
                                           {QStringLiteral("range"), QVariantList{range[0], range[1]}}});
        continue;
      }
      const QVariantList before = fieldInfo[name].value(QStringLiteral("range")).toList();
      fieldInfo[name].insert(QStringLiteral("range"), QVariantList{std::min(before[0].toDouble(), range[0]),
                                                                    std::max(before[1].toDouble(), range[1])});
    }
  }
  for (const QString &name : std::as_const(fieldOrder))
    scene.fields.append(fieldInfo.value(name));

  // What is shown: the regions that have the field asked for, together (T across the fluids
  // and the solids of a heat exchanger, U across its fluids)
  vtkNew<vtkAppendFilter> joined;
  vtkNew<vtkAppendPolyData> boundary;
  int patches = 0;
  int joinedRegions = 0;
  for (const RegionData &data : found) {
    if (found.size() > 1 && !data.internal->GetPointData()->GetArray(request.field.toUtf8().constData()))
      continue;
    joined->AddInputData(data.internal);
    ++joinedRegions;
    for (vtkPolyData *patch : data.patches) {
      boundary->AddInputData(patch);
      ++patches;
    }
  }
  vtkSmartPointer<vtkUnstructuredGrid> internalHeld = found.front().internal;
  if (found.size() > 1 && joinedRegions > 0) {
    joined->MergePointsOff();
    joined->Update();
    internalHeld = joined->GetOutput();
  }
  vtkUnstructuredGrid *internal = internalHeld;
  vtkPointData *points = internal->GetPointData();
  vtkDataArray *colour = points->GetArray(request.field.toUtf8().constData());
  if (!colour) {
    scene.error = QStringLiteral("No field %1 at time %2.").arg(request.field).arg(time);
    return scene;
  }
  scene.field = request.field;
  scene.component = colour->GetNumberOfComponents() > 1 ? qBound(-1, request.component, colour->GetNumberOfComponents() - 1) : 0;
  if (request.fixedRange) {
    scene.range = request.range;
  } else {
    double range[2];
    colour->GetRange(range, scene.component);
    scene.range = {range[0], range[1] > range[0] ? range[1] : range[0] + 1e-12};
  }

  scene.colour = {scene.field, scene.component, scene.range, colour->GetNumberOfComponents()};
  // A part coloured by a field of its own: by its magnitude, over its range at this time;
  // the field the patches show keeps their range
  const auto colourOf = [&](const QString &name) {
    ResultsColour own = scene.colour;
    vtkDataArray *array = name.isEmpty() || name == scene.field ? nullptr : points->GetArray(name.toUtf8().constData());
    if (!array)
      return own;
    double range[2];
    array->GetRange(range, array->GetNumberOfComponents() > 1 ? -1 : 0);
    own.field = name;
    // A scalar's own value: a magnitude would fold its negative values
    own.component = array->GetNumberOfComponents() > 1 ? -1 : 0;
    own.components = array->GetNumberOfComponents();
    own.range = {range[0], range[1] > range[0] ? range[1] : range[0] + 1e-12};
    return own;
  };
  scene.sliceColour = colourOf(request.sliceColour);
  scene.streamlinesColour = colourOf(request.streamlinesColour);

  if (patches > 0 && request.surface) {
    boundary->Update();
    scene.surface = copyOf(boundary->GetOutput());
  }
  if (request.contour) {
    const QString scalar = scalarOf(internal, request.contourField);
    vtkNew<vtkContourFilter> contour;
    contour->SetInputData(internal);
    contour->SetInputArrayToProcess(0, 0, 0, vtkDataObject::FIELD_ASSOCIATION_POINTS, scalar.toUtf8().constData());
    for (int i = 0; i < request.contourValues.size(); ++i)
      contour->SetValue(i, request.contourValues[i]);
    contour->Update();
    scene.contour = copyOf(contour->GetOutput());
  }
  if (request.slice) {
    vtkNew<vtkPlane> plane;
    plane->SetOrigin(request.sliceOrigin.data());
    plane->SetNormal(request.sliceNormal.data());
    // vtkPlaneCutter, without merging points: vtkCutter asks it to merge them, and its
    // merge (vtkAppendDataSets through vtkCleanPolyData, VTK 9.3 to 9.6) leaks 8 bytes a
    // point of the plane at every cut, as ASan showed. A plane drawn with points twice
    // looks the same. One cut each time, so no search tree to keep.
    vtkNew<vtkPlaneCutter> cutter;
    cutter->SetInputData(internal);
    cutter->SetPlane(plane);
    cutter->MergePointsOff();
    cutter->BuildTreeOff();
    cutter->BuildHierarchyOff();
    cutter->Update();
    scene.slice = copyOf(vtkPolyData::SafeDownCast(cutter->GetOutputDataObject(0)));
  }
  if (request.streamlines && points->GetArray("U")) {
    double bounds[6];
    internal->GetBounds(bounds);
    const double diagonal = std::sqrt(std::pow(bounds[1] - bounds[0], 2) + std::pow(bounds[3] - bounds[2], 2) +
                                      std::pow(bounds[5] - bounds[4], 2));
    vtkNew<vtkLineSource> seeds;
    seeds->SetPoint1(request.seedFrom.data());
    seeds->SetPoint2(request.seedTo.data());
    seeds->SetResolution(qMax(1, request.seeds - 1));
    vtkNew<vtkStreamTracer> tracer;
    tracer->SetInputData(internal);
    tracer->SetSourceConnection(seeds->GetOutputPort());
    tracer->SetInputArrayToProcess(0, 0, 0, vtkDataObject::FIELD_ASSOCIATION_POINTS, "U");
    tracer->SetIntegratorTypeToRungeKutta45();
    tracer->SetIntegrationDirectionToBoth();
    tracer->SetMaximumPropagation(3 * diagonal);
    tracer->SetInitialIntegrationStep(0.2);
    tracer->Update();
    scene.streamlines = copyOf(tracer->GetOutput());
  }
  return scene;
}
