#ifndef FLUIDDOMAIN_H
#define FLUIDDOMAIN_H

#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

#include <array>

/**
 * Extracting the fluid domain of a solid part, such as a valve or a pipe fitting, with
 * the fluidx library's mesh backend: from a point on a wetted wall, the walls are
 * flooded up to the rims of the openings, and each opening is capped. The result is a
 * closed STL with one solid of walls and one per opening, named for its patch.
 *
 * Builds without fluidx (RYUJIN_HAS_FLUIDX unset) have none of this, and say so.
 */

struct FluidOpening {
  QString name;
  // A point on or near the opening's rim, where the bore meets the outside
  std::array<double, 3> point{};
};

struct FluidDomainRequest {
  QString input;     // the part's STL
  QString outputDir; // where fluid.stl is written
  // A point on or near one wetted wall, inside the cavity
  std::array<double, 3> seed{};
  QVector<FluidOpening> openings;
  // With no openings, every sharp convex edge can be a rim, and each opening the walls
  // reach is capped as opening_<n> and reported as a suggestion
  bool autoOpenings = false;
  // "exact": the result must be closed and manifold, for any mesher. "snappy": problems
  // with the surface only warn, and a cap that cannot be filled may be a disc.
  QString mode = QStringLiteral("exact");
  // "auto", "planar", "fill", or "disc"; a disc overlaps the part, so its surface is
  // not closed, which snappyHexMesh accepts and cfMesh does not. Only snappy mode
  // allows it.
  QString cap = QStringLiteral("auto");
  // Edges sharper than this are where the walls end
  double featureAngle = 30;
  // How far a rim may stray from a plane and still be capped flat, in the STL's units;
  // 0 is a ten-thousandth of the part's diagonal
  double planarTolerance = 0;
  QString wallsName = QStringLiteral("walls");
};

struct FluidDomainResult {
  bool ok = false;
  QString stlFile; // the closed fluid surface, when ok
  QStringList errors;
  QStringList warnings;
  double volume = 0;
  double area = 0;
  bool watertight = false;
  int wallTriangles = 0;
  bool hasLocation = false;
  // A point inside the fluid, for snappyHexMesh's locationInMesh
  std::array<double, 3> location{};
  // Each as {name, cap, diameter, centroid: [x, y, z], suggested, confidence}: an
  // opening no picked rim names was found, and is suggested; confidence is 0 to 1, or
  // -1 when fluidx did not rate it
  QVariantList openings;

  QVariantMap toVariant() const;
};

/** Whether this build can extract fluid domains. */
bool fluidDomainAvailable();

/** Why the request cannot run; empty if it can. Opening names must be OpenFOAM words,
 *  unique, and not the walls' name. */
QString fluidDomainRequestProblem(const FluidDomainRequest &request);

/** Runs the extraction, which can take a while: call it off the GUI thread. */
FluidDomainResult extractFluidDomain(const FluidDomainRequest &request);

#endif // FLUIDDOMAIN_H
