#ifndef VTKRESULTS_H
#define VTKRESULTS_H

#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <vtkPolyData.h>
#include <vtkSmartPointer.h>

#include <array>

/**
 * What the Results tab asks to see of a case: one time, a field to colour by, and
 * contours, a slice, and streamlines. Read from a QVariantMap (VtkViewport::showResults):
 * {caseDirectory, time, field, component (-1 for a vector's magnitude), range: [min, max]
 * or none for the field's own, contour: {field, values}, slice: {origin, normal},
 * streamlines: {from, to, seeds}}; a feature left out is not drawn.
 */
struct ResultsRequest {
  QString caseDirectory;
  double time = -1;
  QString field = QStringLiteral("p");
  int component = -1;
  bool fixedRange = false;
  std::array<double, 2> range = {0, 1};
  bool contour = false;
  QString contourField;
  QVector<double> contourValues;
  bool slice = false;
  std::array<double, 3> sliceOrigin = {0, 0, 0};
  std::array<double, 3> sliceNormal = {1, 0, 0};
  bool streamlines = false;
  std::array<double, 3> seedFrom = {0, 0, 0};
  std::array<double, 3> seedTo = {0, 0, 0};
  int seeds = 20;

  static ResultsRequest fromVariant(const QVariantMap &map);
};

/** What a worker made of a request, for the render thread to put in the scene. */
struct ResultsScene {
  QString error;
  double time = 0;
  // Every field at the time: {name, components, range: [min, max]}
  QVariantList fields;
  QString field;
  int component = -1;
  std::array<double, 2> range = {0, 1};
  vtkSmartPointer<vtkPolyData> surface;
  vtkSmartPointer<vtkPolyData> contour;
  vtkSmartPointer<vtkPolyData> slice;
  vtkSmartPointer<vtkPolyData> streamlines;
};

// Reads the case at the time and builds what was asked for. Slow for a large case: run
// it on a worker, not on the render thread.
ResultsScene buildResults(const ResultsRequest &request);

#endif // !VTKRESULTS_H
