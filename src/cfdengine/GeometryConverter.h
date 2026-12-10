#pragma once

#include <QString>
#include <QVector>
#include <QStringList>
#include <QVariantMap>

#include "CadOrientation.h"
#include "PlaneSplit.h"

#include <array>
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
  // Applied to the model before it is triangulated (CadOrientation::turnToZ: a file whose
  // program has another up turned to STORM's)
  CadOrientation::Rotation rotation = CadOrientation::identity();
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

// A STEP file cut by a plane (PlaneSplit), what the normal points to kept
struct StepSplit {
  QString error;      // empty on success
  QStringList bodies; // those written, by name
  int cut = 0;        // bodies the plane crossed
  int removed = 0;    // bodies wholly on the other side, left out
  bool hasCap = false;
  // A point inside what is kept, in metres, when location was given and one is found
  bool hasLocation = false;
  std::array<double, 3> location{};
  QStringList warnings;
};
// Writes source's bodies on the kept side to target (STEP, each body named as it was), each
// one the plane crosses cut exactly. With capFile, the faces of the cut (those lying in the
// plane) are written there as one STEP shape, to be a fluid's symmetry port. With location
// (metres), a point inside what is kept is looked for: it, its mirror image in the plane, or
// the middle of the largest body kept. Needs OpenCASCADE.
StepSplit splitStep(const QString &source, const QString &target, const PlaneSplit::Plane &plane,
                    const QString &capFile = {}, const std::array<double, 3> *location = nullptr);

// source's bodies turned by rotation (about the origin) and written to target, each under its
// name, in metres; empty, or why it could not. Needs OpenCASCADE.
QString turnStep(const QString &source, const QString &target, const CadOrientation::Rotation &rotation);

// A STEP file's bodies, as the reader places them: each one's name and volume (m³), in the
// order the reader finds them, which extractStepBodies takes. Each solid of a part is a body
// of its own (a part of five solids is five, <name>.1 to <name>.5), then each shell in no
// solid, as fluidx reads them: so an index here is the body's index in the view and the
// project tree (body:<id>/<index>). Needs OpenCASCADE.
struct StepBody {
  QString name;
  double volume = 0;
};
struct StepBodies {
  QString error;
  QVector<StepBody> bodies;
};
StepBodies listStepBodies(const QString &source);
// Writes the bodies of source with these indices (listStepBodies' order) to target, a STEP
// file of those bodies under their names, in metres; or with merged, one body of the union of
// their solids (a body may be a compound of several) named merged (a tube bundle with its tie
// rods, as one conductor: no faces inside it);
// empty, or why it could not
QString extractStepBodies(const QString &source, const QString &target, const QList<int> &indices, const QString &merged = {});
// Each body with these indices to a STEP file of its own, in metres: targets pairs a body's
// index with its file and the name its body takes there. One read of source, so 50 bodies of a
// large assembly take one read, not 50; empty, or why it could not
QString extractStepBodiesApart(const QString &source, const QList<QPair<int, QPair<QString, QString>>> &targets);

// A STEP file's bodies edited (the project's copy of a part, MeshWorkflow::editCadBodies):
// those removed left out, and those combined (two or more) replaced by the union of their
// solids where the first of them was, named combinedName (else the first's name); every
// other body kept in its order and with its name, written to target in metres. pieces is how
// many solids the union made (more than one where they do not touch), bodies how many the
// file has now; error says why nothing was written
struct StepBodiesEdit {
  QString error;
  int pieces = 0;
  int bodies = 0;
};
StepBodiesEdit editStepBodies(const QString &source, const QString &target, const QList<int> &removed, const QList<int> &combined,
                              const QString &combinedName = {});

// A part's name as an STL solid and an OpenFOAM word: letters, digits, and _, not starting with
// a digit; unique among `taken`, which it joins
QString partName(const QString &wanted, QStringList &taken, const QString &fallback = QStringLiteral("part"));

} // namespace GeometryConverter
