#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <mutex>

// Turns an OBJ or STEP file into an ASCII STL the rest of STORM reads, one solid per part:
// an OBJ's groups or objects, a STEP's bodies (by their names in the file). STEP needs
// OpenCASCADE (STORM_HAS_OCCT); OBJ needs nothing.
namespace GeometryConverter {

struct Result {
  QString error;        // empty on success
  QStringList parts;    // the STL's solids, in order
  qint64 triangles = 0;
  // The file said what its numbers mean, and the STL is in metres (STEP); else as written (OBJ)
  bool inMetres = false;
  QStringList warnings;
};

struct StepOptions {
  // Largest distance of a triangle from the surface; 0 is a fraction (relativeDeflection) of
  // the model's diagonal
  double linearDeflection = 0;
  double relativeDeflection = 0.0005;
  // Largest angle between neighbouring triangles' normals on a curved face, in radians
  double angularDeflection = 0.2618; // 15 degrees
};

// From {deviation, deviationUnit ("%" of the model's diagonal, or "mm"), angle (degrees)};
// any left out keep the defaults
StepOptions stepOptions(const QVariantMap &options);

// Held while a STEP file is read or written: OpenCASCADE's data exchange keeps its settings
// in globals (Interface_Static) that its readers set up on first use and its writers change,
// so two at once on worker threads corrupted the heap (two STEP files of a project read
// for the view as it opened)
std::mutex &stepExchangeMutex();

// "obj", "step", or "stp" (any case)
bool convertible(const QString &path);
bool isStep(const QString &path);
// Whether this build reads STEP
bool stepSupported();

Result toStl(const QString &source, const QString &stl, const StepOptions &options = {});
Result objToStl(const QString &source, const QString &stl);
Result stepToStl(const QString &source, const QString &stl, const StepOptions &options = {});
// A fluid domain's STEP and its ports, each a STEP file of faces: the fluid's faces on a
// port are that port's solid, named by the file's base name, and the rest one solid of
// wallsName. In metres, as stepToStl. Needs OpenCASCADE.
Result fluidToStl(const QString &source, const QStringList &ports, const QString &stl, const StepOptions &options = {},
                  const QString &wallsName = QStringLiteral("walls"));

// A part's name as an STL solid and an OpenFOAM word: letters, digits, and _, not starting with
// a digit; unique among `taken`, which it joins
QString partName(const QString &wanted, QStringList &taken, const QString &fallback = QStringLiteral("part"));

} // namespace GeometryConverter
