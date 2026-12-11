#ifndef VTKRESULTS_H
#define VTKRESULTS_H

#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <vtkPolyData.h>
#include <vtkSmartPointer.h>

#include <array>
#include <utility>
#include <vector>

/**
 * What the Postprocessing tab asks to see of a case: one time, a field to colour the
 * patches by, and isosurfaces, a contour plane, and streamlines. Read from a QVariantMap
 * (VtkViewport::showResults): {caseDirectory, time, field, component (-1 for a vector's
 * magnitude), range: [min, max] or none for the field's own, surface: false to leave the
 * patches out, contour: {field, values} (isosurfaces, coloured by field), slice: {origin,
 * normal, colour} (the contour plane), phaseVolumes: true (each alpha.*'s volume), phases:
 * [{name, fraction, solved, colour}] and interfaces: true (each phase's interface), streamlines: {source (SeedSource's JSON) or from and to (a line), seeds, colour}}; a feature
 * left out is not drawn. A colour that is not a field at the time falls back to field.
 * A field or colour of ":solid" is one colour (the patches still need a field to read).
 */
struct ResultsRequest {
  QString caseDirectory;
  double time = -1;
  QString field = QStringLiteral("p");
  // The patches (and isosurfaces) in one colour: field is then any one at the time
  bool surfaceSolid = false;
  int component = -1;
  bool fixedRange = false;
  std::array<double, 2> range = {0, 1};
  bool surface = true;
  bool contour = false;
  QString contourField;
  QVector<double> contourValues;
  bool slice = false;
  std::array<double, 3> sliceOrigin = {0, 0, 0};
  std::array<double, 3> sliceNormal = {1, 0, 0};
  QString sliceColour;
  bool streamlines = false;
  // Where the streamlines start (SeedSource: a line, sphere, cylinder, or rectangle)
  QJsonObject seedSource;
  int seeds = 20;
  QString streamlinesColour;
  // Volume of fluid: each phase fraction's volume (its integral over the cells) and the
  // domain's
  bool phaseVolumes = false;
  // Volume of fluid: the phases in order, each with its fraction (unsolved for interFoam's
  // second, 1 minus the first) and colour (#rrggbb); a field or colour of ":phases" is each
  // cell's main phase, the one with the largest fraction
  struct Phase {
    QString name;
    QString fraction;
    bool solved = true;
    QString colour;
  };
  QVector<Phase> phases;
  // Each solved fraction's 0.5, in its phase's colour
  bool interfaces = false;

  static ResultsRequest fromVariant(const QVariantMap &map);
};

/** A field colouring part of the scene: a vector by its magnitude or a component. */
struct ResultsColour {
  QString field;
  int component = -1;
  std::array<double, 2> range = {0, 1};
  // Of the field: a component is named only for a vector
  int components = 1;
  // One colour, not the field's
  bool solid = false;
  // A category for each value 0, 1, ... (":phases": each phase's name and colour), drawn
  // from the cells' own values, not interpolated between them
  QStringList categories;
  QStringList categoryColours;
  bool operator==(const ResultsColour &other) const {
    return field == other.field && component == other.component && range == other.range && solid == other.solid;
  }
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
  // How the patches and isosurfaces, the slice, and the streamlines are coloured
  ResultsColour colour;
  ResultsColour sliceColour;
  ResultsColour streamlinesColour;
  // Streamlines drawn (each a line from a seed both ways), and why there are none
  int streamlineCount = 0;
  QString streamlinesNote;
  // With phaseVolumes: {field, volume} for each phase fraction at the time, and the
  // domain's volume, in m³
  QVariantList phaseVolumes;
  double domainVolume = 0;
  // With interfaces: each phase's interface (its fraction's 0.5) and its colour (#rrggbb)
  std::vector<std::pair<vtkSmartPointer<vtkPolyData>, QString>> interfaces;
};

// Reads the case at the time and builds what was asked for. Slow for a large case: run
// it on a worker, not on the render thread.
ResultsScene buildResults(const ResultsRequest &request);

#endif // !VTKRESULTS_H
