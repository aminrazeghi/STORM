#include "VtkResults.h"
#include "MeshSlice.h"

#include "cfdengine/ResultsView.h"
#include "cfdengine/SeedSource.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include <vtkAppendFilter.h>
#include <vtkAppendPolyData.h>
#include <vtkCompositeDataSet.h>
#include <vtkCellData.h>
#include <vtkCellType.h>
#include <vtkIdList.h>
#include <vtkCellArray.h>
#include <vtkCellSizeFilter.h>
#include <vtkContourFilter.h>
#include <vtkDataArray.h>
#include <vtkDoubleArray.h>
#include <vtkFeatureEdges.h>
#include <vtkInformation.h>
#include <vtkIntArray.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkOpenFOAMReader.h>
#include <vtkPOpenFOAMReader.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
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

// The array of each cell's main phase, the one whose fraction is largest there (a phase
// without its own field is 1 minus the others'), added to a data set's cell values; false
// where a solved fraction is missing
const char *const kMainPhase = "storm_phase";
bool markMainPhase(vtkCellData *cells, const QVector<ResultsRequest::Phase> &phases) {
  if (!cells || phases.size() < 2)
    return false;
  std::vector<vtkDataArray *> fractions;
  vtkIdType count = -1;
  for (const ResultsRequest::Phase &phase : phases) {
    vtkDataArray *array = phase.solved ? cells->GetArray(phase.fraction.toUtf8().constData()) : nullptr;
    if (phase.solved && (!array || array->GetNumberOfComponents() != 1))
      return false;
    if (array)
      count = array->GetNumberOfTuples();
    fractions.push_back(array);
  }
  if (count < 0)
    return false;
  // Whole numbers, as the colour table's categories are (vtkLookupTable's indexed lookup
  // matches a value to its annotation by type too)
  vtkNew<vtkIntArray> main;
  main->SetName(kMainPhase);
  main->SetNumberOfTuples(count);
  for (vtkIdType cell = 0; cell < count; ++cell) {
    double solvedSum = 0;
    for (vtkDataArray *array : fractions)
      solvedSum += array ? array->GetComponent(cell, 0) : 0;
    int best = 0;
    double bestValue = -1;
    for (int k = 0; k < int(fractions.size()); ++k) {
      const double value = fractions[k] ? fractions[k]->GetComponent(cell, 0) : 1 - solvedSum;
      if (value > bestValue)
        best = k, bestValue = value;
    }
    main->SetValue(cell, best);
  }
  cells->AddArray(main);
  return true;
}

// A surface whose cells each have points of their own, carrying the cell's main phase as
// point values: a cell's colour without blending into its neighbours', drawn as point
// colours (colours from cell values drew almost nothing on Mesa's software renderer)
vtkSmartPointer<vtkPolyData> phasePerCell(vtkPolyData *data) {
  vtkDataArray *main = data ? data->GetCellData()->GetArray(kMainPhase) : nullptr;
  if (!main)
    return data;
  auto out = vtkSmartPointer<vtkPolyData>::New();
  vtkNew<vtkPoints> points;
  vtkNew<vtkCellArray> polys, lines;
  vtkNew<vtkIntArray> values;
  values->SetName(kMainPhase);
  vtkNew<vtkIdList> ids;
  for (vtkIdType cell = 0; cell < data->GetNumberOfCells(); ++cell) {
    data->GetCellPoints(cell, ids);
    const int type = data->GetCellType(cell);
    vtkCellArray *target = type == VTK_LINE || type == VTK_POLY_LINE ? lines.Get() : polys.Get();
    target->InsertNextCell(ids->GetNumberOfIds());
    const int value = int(main->GetComponent(cell, 0));
    for (vtkIdType k = 0; k < ids->GetNumberOfIds(); ++k) {
      target->InsertCellPoint(points->InsertNextPoint(data->GetPoint(ids->GetId(k))));
      values->InsertNextValue(value);
    }
  }
  out->SetPoints(points);
  out->SetPolys(polys);
  if (lines->GetNumberOfCells() > 0)
    out->SetLines(lines);
  out->GetPointData()->AddArray(values);
  return out;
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
  request.surfaceSolid = request.field == QLatin1String(":solid");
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
    // The seed source (SeedSource), or a line from and to
    // As JSON text, or a map
    const QVariant source = streamlines.value(QStringLiteral("source"));
    request.seedSource = source.typeId() == QMetaType::QString
                             ? QJsonDocument::fromJson(source.toString().toUtf8()).object()
                             : QJsonObject::fromVariantMap(source.toMap());
    if (request.seedSource.isEmpty()) {
      const auto end = [](const std::array<double, 3> &p) { return QJsonArray{p[0], p[1], p[2]}; };
      request.seedSource = QJsonObject{{QStringLiteral("type"), QStringLiteral("line")},
                                       {QStringLiteral("p1"), end(vector(streamlines.value(QStringLiteral("from")), {0, 0, 0}))},
                                       {QStringLiteral("p2"), end(vector(streamlines.value(QStringLiteral("to")), {0, 0, 0}))}};
    }
    request.seeds = qBound(1, streamlines.value(QStringLiteral("seeds"), 20).toInt(), 500);
    request.streamlinesColour = streamlines.value(QStringLiteral("colour")).toString();
  }
  request.phaseVolumes = map.value(QStringLiteral("phaseVolumes")).toBool();
  for (const QVariant &value : map.value(QStringLiteral("phases")).toList()) {
    const QVariantMap phase = value.toMap();
    request.phases.append({phase.value(QStringLiteral("name")).toString(), phase.value(QStringLiteral("fraction")).toString(),
                           phase.value(QStringLiteral("solved"), true).toBool(), phase.value(QStringLiteral("colour")).toString()});
  }
  request.interfaces = map.value(QStringLiteral("interfaces")).toBool();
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

  // The regions that have a field, together (T across the fluids and the solids of a heat
  // exchanger, U across its fluids): vtkAppendFilter keeps only the arrays every input has,
  // so a region without the field would take it away from the others
  const auto regionsWith = [&found](const QString &field) {
    if (found.size() == 1)
      return vtkSmartPointer<vtkUnstructuredGrid>(found.front().internal);
    vtkNew<vtkAppendFilter> joined;
    int joinedRegions = 0;
    for (const RegionData &data : found) {
      if (!data.internal->GetPointData()->GetArray(field.toUtf8().constData()))
        continue;
      joined->AddInputData(data.internal);
      ++joinedRegions;
    }
    if (joinedRegions == 0)
      return vtkSmartPointer<vtkUnstructuredGrid>(found.front().internal);
    joined->MergePointsOff();
    joined->Update();
    return vtkSmartPointer<vtkUnstructuredGrid>(joined->GetOutput());
  };
  // Each cell's main phase, on the cells and the patches, where the request names the phases
  const bool byPhase = request.field == QLatin1String(":phases");
  bool phasesMarked = false;
  if (request.phases.size() >= 2) {
    for (const RegionData &data : found) {
      if (!markMainPhase(data.internal->GetCellData(), request.phases))
        continue;
      phasesMarked = true;
      for (vtkPolyData *patch : data.patches)
        markMainPhase(patch->GetCellData(), request.phases);
    }
  }
  ResultsColour phaseColour;
  phaseColour.field = QStringLiteral(":phases");
  phaseColour.component = 0;
  phaseColour.range = {-0.5, double(request.phases.size()) - 0.5};
  for (const ResultsRequest::Phase &phase : request.phases) {
    phaseColour.categories << phase.name;
    phaseColour.categoryColours << phase.colour;
  }
  if (byPhase && !phasesMarked) {
    scene.error = QStringLiteral("No phase fractions at time %1 to colour the phases by.").arg(time);
    return scene;
  }
  // Coloured solid, the patches of every region show, and the field read is any one; by
  // phase, the first phase's solved fraction (the patches of the regions with phases)
  QString firstSolved;
  for (const ResultsRequest::Phase &phase : request.phases) {
    if (firstSolved.isEmpty() && phase.solved)
      firstSolved = phase.fraction;
  }
  const QString field = request.surfaceSolid ? (fieldOrder.isEmpty() ? QString() : fieldOrder.first())
                        : byPhase            ? firstSolved
                                             : request.field;
  vtkNew<vtkAppendPolyData> boundary;
  int patches = 0;
  for (const RegionData &data : found) {
    if (found.size() > 1 && !request.surfaceSolid && !data.internal->GetPointData()->GetArray(field.toUtf8().constData()))
      continue;
    for (vtkPolyData *patch : data.patches) {
      boundary->AddInputData(patch);
      ++patches;
    }
  }
  vtkSmartPointer<vtkUnstructuredGrid> internalHeld = regionsWith(field);
  vtkUnstructuredGrid *internal = internalHeld;
  vtkPointData *points = internal->GetPointData();
  vtkDataArray *colour = points->GetArray(field.toUtf8().constData());
  if (!colour) {
    scene.error = field.isEmpty() ? QStringLiteral("No fields at time %1.").arg(time)
                                  : QStringLiteral("No field %1 at time %2.").arg(field).arg(time);
    return scene;
  }
  scene.field = field;
  scene.component = colour->GetNumberOfComponents() > 1 ? qBound(-1, request.component, colour->GetNumberOfComponents() - 1) : 0;
  if (request.fixedRange) {
    scene.range = request.range;
  } else {
    double range[2];
    colour->GetRange(range, scene.component);
    scene.range = {range[0], range[1] > range[0] ? range[1] : range[0] + 1e-12};
  }

  scene.colour = {scene.field, scene.component, scene.range, colour->GetNumberOfComponents()};
  scene.colour.solid = request.surfaceSolid;
  if (byPhase) {
    scene.colour = phaseColour;
    scene.field = phaseColour.field;
    scene.component = 0;
    scene.range = phaseColour.range;
  }
  // A part coloured by a field of its own: by its magnitude, over its range at this time;
  // the field the patches show keeps their range
  const auto colourOf = [&](const QString &name, vtkPointData *in) {
    ResultsColour own = scene.colour;
    own.solid = name == QLatin1String(":solid");
    if (own.solid)
      return own;
    if (name == QLatin1String(":phases") && phasesMarked)
      return phaseColour;
    vtkDataArray *array = name.isEmpty() || name == scene.field ? nullptr : in->GetArray(name.toUtf8().constData());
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
  scene.sliceColour = colourOf(request.sliceColour, points);

  // Each phase's volume: its fraction times each cell's volume, summed over the regions
  if (request.phaseVolumes) {
    QMap<QString, double> volumes;
    QStringList phaseOrder;
    for (const RegionData &data : found) {
      vtkNew<vtkCellSizeFilter> sizes;
      sizes->SetInputData(data.internal);
      sizes->ComputeVertexCountOff();
      sizes->ComputeLengthOff();
      sizes->ComputeAreaOff();
      sizes->ComputeVolumeOn();
      sizes->ComputeSumOff();
      sizes->Update();
      vtkDataArray *cellVolumes = vtkDataSet::SafeDownCast(sizes->GetOutput())->GetCellData()->GetArray(sizes->GetVolumeArrayName());
      if (!cellVolumes)
        continue;
      vtkCellData *cells = data.internal->GetCellData();
      for (vtkIdType cell = 0; cell < cellVolumes->GetNumberOfTuples(); ++cell)
        scene.domainVolume += cellVolumes->GetComponent(cell, 0);
      for (int i = 0; i < cells->GetNumberOfArrays(); ++i) {
        vtkDataArray *fraction = cells->GetArray(i);
        const QString name = fraction && fraction->GetName() ? QString::fromUtf8(fraction->GetName()) : QString();
        if (!name.startsWith(QLatin1String("alpha.")) || fraction->GetNumberOfComponents() != 1 ||
            fraction->GetNumberOfTuples() != cellVolumes->GetNumberOfTuples())
          continue;
        if (!phaseOrder.contains(name))
          phaseOrder << name;
        double sum = 0;
        for (vtkIdType cell = 0; cell < fraction->GetNumberOfTuples(); ++cell)
          sum += fraction->GetComponent(cell, 0) * cellVolumes->GetComponent(cell, 0);
        volumes[name] += sum;
      }
    }
    for (const QString &name : std::as_const(phaseOrder))
      scene.phaseVolumes.append(QVariantMap{{QStringLiteral("field"), name}, {QStringLiteral("volume"), volumes.value(name)}});
  }

  if (patches > 0 && request.surface) {
    boundary->Update();
    scene.surface = copyOf(boundary->GetOutput());
    if (byPhase)
      scene.surface = phasePerCell(scene.surface);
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
  // Each phase's interface: its solved fraction's 0.5, in its colour
  if (request.interfaces) {
    for (const ResultsRequest::Phase &phase : request.phases) {
      if (!phase.solved || !internal->GetPointData()->GetArray(phase.fraction.toUtf8().constData()))
        continue;
      vtkNew<vtkContourFilter> contour;
      contour->SetInputData(internal);
      contour->SetInputArrayToProcess(0, 0, 0, vtkDataObject::FIELD_ASSOCIATION_POINTS, phase.fraction.toUtf8().constData());
      contour->SetValue(0, 0.5);
      contour->ComputeScalarsOff();
      contour->Update();
      if (contour->GetOutput()->GetNumberOfPoints() == 0)
        continue;
      // With its boundary's edges as lines: a 2-D case's interface is a ribbon across its one
      // cell, seen edge on from the front, where only lines show
      vtkNew<vtkFeatureEdges> edges;
      edges->SetInputData(contour->GetOutput());
      edges->BoundaryEdgesOn();
      edges->FeatureEdgesOff();
      edges->NonManifoldEdgesOff();
      edges->ManifoldEdgesOff();
      edges->ColoringOff();
      vtkNew<vtkAppendPolyData> both;
      both->AddInputData(contour->GetOutput());
      both->AddInputConnection(edges->GetOutputPort());
      both->Update();
      scene.interfaces.emplace_back(copyOf(both->GetOutput()), phase.colour);
    }
  }
  if (request.slice) {
    // One polygon a cell, its edges the cell's, so the mesh's edges can be drawn on it
    // (MeshSlice's cutCells: vtkPlaneCutter would make triangles of it, and vtkCutter
    // merges points through vtkCleanPolyData, which leaks 8 bytes a point at every cut in
    // VTK 9.3 to 9.6, as ASan showed)
    scene.slice = cutCells(internal, request.sliceOrigin.data(), request.sliceNormal.data());
    if (scene.sliceColour.field == QLatin1String(":phases"))
      scene.slice = phasePerCell(scene.slice);
  }
  if (request.streamlines) {
    // On the regions with a velocity, whatever the patches show: a solid has none
    vtkSmartPointer<vtkUnstructuredGrid> flow = regionsWith(QStringLiteral("U"));
    if (!flow->GetPointData()->GetArray("U")) {
      scene.streamlinesNote = QStringLiteral("No velocity U at this time, so no streamlines.");
    } else {
      // Coloured by U unless another field is asked for; the patches' field only where the
      // flow has it
      scene.streamlinesColour = colourOf(request.streamlinesColour.isEmpty() ? QStringLiteral("U") : request.streamlinesColour,
                                         flow->GetPointData());
      if (!scene.streamlinesColour.solid && !flow->GetPointData()->GetArray(scene.streamlinesColour.field.toUtf8().constData()))
        scene.streamlinesColour = colourOf(QStringLiteral("U"), flow->GetPointData());
      double bounds[6];
      flow->GetBounds(bounds);
      const double diagonal = std::sqrt(std::pow(bounds[1] - bounds[0], 2) + std::pow(bounds[3] - bounds[2], 2) +
                                        std::pow(bounds[5] - bounds[4], 2));
      vtkNew<vtkPoints> seedPoints;
      for (const SeedSource::Point &p : SeedSource::points(request.seedSource, request.seeds))
        seedPoints->InsertNextPoint(p.data());
      vtkNew<vtkPolyData> seeds;
      seeds->SetPoints(seedPoints);
      vtkNew<vtkStreamTracer> tracer;
      tracer->SetInputData(flow);
      tracer->SetSourceData(seeds);
      tracer->SetInputArrayToProcess(0, 0, 0, vtkDataObject::FIELD_ASSOCIATION_POINTS, "U");
      tracer->SetIntegratorTypeToRungeKutta45();
      tracer->SetIntegrationDirectionToBoth();
      tracer->SetMaximumPropagation(3 * diagonal);
      tracer->SetInitialIntegrationStep(0.2);
      tracer->Update();
      scene.streamlines = copyOf(tracer->GetOutput());
      scene.streamlineCount = scene.streamlines ? int(scene.streamlines->GetNumberOfCells()) : 0;
      // Seeds outside the flow, or on its boundary, start nothing
      if (seedPoints->GetNumberOfPoints() == 0)
        scene.streamlinesNote = QStringLiteral("The seed source has no points: ") + SeedSource::problems(request.seedSource).join(QLatin1Char(' '));
      else if (scene.streamlineCount == 0)
        scene.streamlinesNote = QStringLiteral("No seed is inside the flow: move the seed source into the fluid.");
    }
  }
  return scene;
}
