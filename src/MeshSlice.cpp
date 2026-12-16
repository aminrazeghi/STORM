#include "MeshSlice.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <vtkCompositeDataSet.h>
#include <vtkInformation.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkNew.h>
#include <vtkOpenFOAMReader.h>
#include <vtkPOpenFOAMReader.h>
#include <vtkCellArray.h>
#include <vtkCellData.h>
#include <vtkGenericCell.h>
#include <vtkIdList.h>
#include <vtkMath.h>
#include <vtkPointData.h>
#include <vtkPoints.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace {

// The file that changes with the mesh: owner, the case's or the first processor's
QFileInfo ownerFile(const QDir &directory, bool decomposed) {
  const QString base = decomposed ? QStringLiteral("processor0/constant/polyMesh/owner") : QStringLiteral("constant/polyMesh/owner");
  const QFileInfo plain(directory.filePath(base));
  return plain.exists() ? plain : QFileInfo(directory.filePath(base + QStringLiteral(".gz")));
}

} // namespace

vtkSmartPointer<vtkPolyData> cutCells(vtkUnstructuredGrid *grid, const double point[3], const double normal[3]) {
  auto output = vtkSmartPointer<vtkPolyData>::New();
  if (!grid || grid->GetNumberOfCells() == 0)
    return output;
  double n[3] = {normal[0], normal[1], normal[2]};
  if (vtkMath::Normalize(n) == 0)
    return output;
  // Two directions in the plane, to order each polygon's corners by angle
  double u[3], v[3];
  vtkMath::Perpendiculars(n, u, v, 0);

  // Each point's distance from the plane, once
  vtkPoints *points = grid->GetPoints();
  const vtkIdType pointCount = grid->GetNumberOfPoints();
  // A point on the plane counts as just above it, so a plane on the cells' faces (the middle
  // of a block of an even count) cuts the cells below at those faces, once, rather than
  // touching both sides and crossing none
  const double onPlane = 1e-9 * std::sqrt(grid->GetLength2());
  std::vector<double> distance(pointCount);
  for (vtkIdType i = 0; i < pointCount; ++i) {
    double x[3];
    points->GetPoint(i, x);
    const double d = (x[0] - point[0]) * n[0] + (x[1] - point[1]) * n[1] + (x[2] - point[2]) * n[2];
    distance[i] = std::abs(d) <= onPlane ? onPlane : d;
  }

  vtkNew<vtkPoints> corners;
  vtkNew<vtkCellArray> polygons;
  vtkPointData *in = grid->GetPointData();
  vtkPointData *out = output->GetPointData();
  out->InterpolateAllocate(in);
  // Each polygon its cell's values too: a cell's own value, such as its main phase
  vtkCellData *cellsIn = grid->GetCellData();
  vtkCellData *cellsOut = output->GetCellData();
  cellsOut->CopyAllocate(cellsIn);
  vtkNew<vtkIdList> cellPoints;
  vtkNew<vtkGenericCell> cell;
  struct Corner {
    double angle;
    vtkIdType a, b;
    double t;
  };
  std::vector<Corner> found;
  for (vtkIdType id = 0; id < grid->GetNumberOfCells(); ++id) {
    grid->GetCellPoints(id, cellPoints);
    double low = std::numeric_limits<double>::max(), high = -low;
    for (vtkIdType k = 0; k < cellPoints->GetNumberOfIds(); ++k) {
      const double d = distance[cellPoints->GetId(k)];
      low = std::min(low, d);
      high = std::max(high, d);
    }
    // Crossed, not touched
    if (!(low < 0 && high > 0))
      continue;
    grid->GetCell(id, cell);
    found.clear();
    double middle[3] = {0, 0, 0};
    for (int e = 0; e < cell->GetNumberOfEdges(); ++e) {
      vtkCell *edge = cell->GetEdge(e);
      const vtkIdType a = edge->GetPointId(0), b = edge->GetPointId(1);
      const double da = distance[a], db = distance[b];
      // Where it changes side; an end on the plane counts for the edge leaving from it
      if ((da < 0) == (db < 0))
        continue;
      const double t = da / (da - db);
      double pa[3], pb[3];
      points->GetPoint(a, pa);
      points->GetPoint(b, pb);
      double x[3];
      for (int k = 0; k < 3; ++k)
        x[k] = pa[k] + t * (pb[k] - pa[k]);
      found.push_back({0, a, b, t});
      for (int k = 0; k < 3; ++k)
        middle[k] += x[k];
    }
    if (found.size() < 3)
      continue;
    for (double &m : middle)
      m /= double(found.size());
    for (Corner &corner : found) {
      double pa[3], pb[3];
      points->GetPoint(corner.a, pa);
      points->GetPoint(corner.b, pb);
      double r[3];
      for (int k = 0; k < 3; ++k)
        r[k] = pa[k] + corner.t * (pb[k] - pa[k]) - middle[k];
      corner.angle = std::atan2(vtkMath::Dot(r, v), vtkMath::Dot(r, u));
    }
    std::sort(found.begin(), found.end(), [](const Corner &x, const Corner &y) { return x.angle < y.angle; });
    cellsOut->CopyData(cellsIn, id, polygons->InsertNextCell(vtkIdType(found.size())));
    for (const Corner &corner : found) {
      double pa[3], pb[3];
      points->GetPoint(corner.a, pa);
      points->GetPoint(corner.b, pb);
      double x[3];
      for (int k = 0; k < 3; ++k)
        x[k] = pa[k] + corner.t * (pb[k] - pa[k]);
      const vtkIdType made = corners->InsertNextPoint(x);
      out->InterpolateEdge(in, made, corner.a, corner.b, corner.t);
      polygons->InsertCellPoint(made);
    }
  }
  output->SetPoints(corners);
  output->SetPolys(polygons);
  return output;
}

MeshSlice::Cut MeshSlice::cut(const QString &caseDirectory, int axis, double fraction) {
  Cut result;
  const QDir directory(caseDirectory);
  const QString marker = directory.filePath(QStringLiteral("case.foam"));
  const bool decomposed = !directory.exists(QStringLiteral("constant/polyMesh/boundary")) &&
                          directory.exists(QStringLiteral("processor0/constant/polyMesh/boundary"));
  const QFileInfo owner = ownerFile(directory, decomposed);
  if (!QFile::exists(marker) || !owner.exists()) {
    result.error = QStringLiteral("There is no mesh to slice.");
    return result;
  }

  std::lock_guard<std::mutex> lock(m_mutex);
  if (!m_cells || m_caseDirectory != caseDirectory || m_ownerModified != owner.lastModified() || m_ownerSize != owner.size()) {
    m_cells = nullptr;
    vtkSmartPointer<vtkOpenFOAMReader> reader;
    if (decomposed) {
      auto parallel = vtkSmartPointer<vtkPOpenFOAMReader>::New();
      parallel->SetCaseType(vtkPOpenFOAMReader::DECOMPOSED_CASE);
      reader = parallel;
    } else {
      reader = vtkSmartPointer<vtkOpenFOAMReader>::New();
    }
    reader->SetFileName(QFile::encodeName(marker).constData());
    reader->SetCreateCellToPoint(0);
    reader->SetReadZones(0);
    // A refined cell stays the polyhedron it is (VTK 9.3 on keeps polyhedra whole, and 9.6
    // has no switch for it), not tetrahedra and pyramids
    reader->UpdateInformation();
    // The whole mesh's cells (a split mesh's regions are the same cells), no patches
    reader->DisableAllPatchArrays();
    reader->SetPatchArrayStatus("internalMesh", 1);
    reader->DisableAllCellArrays();
    reader->DisableAllPointArrays();
    reader->DisableAllLagrangianArrays();
    reader->Update();
    // At the top, or in the block defaultRegion where the case has regions (a split
    // mesh: constant/<region>/polyMesh beside the whole one)
    const auto internalOf = [](vtkMultiBlockDataSet *blocks) -> vtkUnstructuredGrid * {
      for (unsigned int i = 0; blocks && i < blocks->GetNumberOfBlocks(); ++i) {
        const char *name = blocks->GetMetaData(i)->Get(vtkCompositeDataSet::NAME());
        if (name && QLatin1String(name) == QLatin1String("internalMesh"))
          return vtkUnstructuredGrid::SafeDownCast(blocks->GetBlock(i));
      }
      return nullptr;
    };
    vtkMultiBlockDataSet *output = reader->GetOutput();
    m_cells = internalOf(output);
    for (unsigned int i = 0; !m_cells && output && i < output->GetNumberOfBlocks(); ++i) {
      const char *name = output->GetMetaData(i)->Get(vtkCompositeDataSet::NAME());
      if (name && QLatin1String(name) == QLatin1String("defaultRegion"))
        m_cells = internalOf(vtkMultiBlockDataSet::SafeDownCast(output->GetBlock(i)));
    }
    if (!m_cells || m_cells->GetNumberOfCells() == 0) {
      m_cells = nullptr;
      result.error = QStringLiteral("Could not read the mesh's cells.");
      return result;
    }
    m_caseDirectory = caseDirectory;
    m_ownerModified = owner.lastModified();
    m_ownerSize = owner.size();
  }

  m_cells->GetBounds(result.bounds.data());
  axis = std::clamp(axis, 0, 2);
  const double low = result.bounds[2 * axis];
  const double high = result.bounds[2 * axis + 1];
  // Just inside the mesh at its ends, where it would cut nothing
  const double margin = (high - low) * 1e-6;
  result.at = std::clamp(low + std::clamp(fraction, 0.0, 1.0) * (high - low), low + margin, high - margin);
  double origin[3] = {(result.bounds[0] + result.bounds[1]) / 2, (result.bounds[2] + result.bounds[3]) / 2,
                      (result.bounds[4] + result.bounds[5]) / 2};
  origin[axis] = result.at;
  double normal[3] = {0, 0, 0};
  normal[axis] = 1;
  result.surface = cutCells(m_cells, origin, normal);
  result.cells = result.surface->GetNumberOfCells();
  return result;
}

void MeshSlice::forget() {
  std::lock_guard<std::mutex> lock(m_mutex);
  m_cells = nullptr;
  m_caseDirectory.clear();
}
