#ifndef MESHSLICE_H
#define MESHSLICE_H

#include <QDateTime>
#include <QString>

#include <vtkPolyData.h>
#include <vtkSmartPointer.h>
#include <vtkUnstructuredGrid.h>

#include <array>
#include <mutex>

/**
 * MeshSlice — a plane through a mesh's cells, for the Meshing tab's Slice: what each cell
 * crossed by the plane leaves on it, a polygon whose edges are the cell's, so the sizes
 * and refinement inside the mesh show on one surface (a polygon a cell, not the cells'
 * faces). Polyhedra stay whole (vtkOpenFOAMReader would split a refined hex with hanging
 * nodes into tetrahedra and pyramids, whose edges would show instead of the cell's).
 *
 * The cells are read once, on a worker, and kept until the mesh on disk changes or
 * forget() is called, so moving the plane only cuts again. Thread-safe.
 */
// The plane through point with normal cut across grid's cells: one polygon a cell it crosses,
// its corners where the plane meets the cell's edges, in order around their middle; the
// point data interpolated there (fields too, for results). vtkPlaneCutter makes triangles of
// an unstructured grid, whose diagonals would show as edges, and vtkCutter merges points
// through vtkCleanPolyData, which leaks (VtkResults.cpp).
vtkSmartPointer<vtkPolyData> cutCells(vtkUnstructuredGrid *grid, const double point[3], const double normal[3]);

class MeshSlice {
public:
  struct Cut {
    QString error;
    vtkSmartPointer<vtkPolyData> surface;
    // The mesh's bounds and the plane's place along its axis, in metres
    std::array<double, 6> bounds = {};
    double at = 0;
    vtkIdType cells = 0;
  };

  // A plane across axis (0 x, 1 y, 2 z) at fraction (0 to 1) of the mesh's extent along it
  Cut cut(const QString &caseDirectory, int axis, double fraction);
  // Drops the cells read, as a mesh replaced or the slice put away
  void forget();

private:
  std::mutex m_mutex;
  QString m_caseDirectory;
  QDateTime m_ownerModified;
  qint64 m_ownerSize = -1;
  vtkSmartPointer<vtkUnstructuredGrid> m_cells;
};

#endif // !MESHSLICE_H
