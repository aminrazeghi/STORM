#ifndef FLUIDDOMAIN_H
#define FLUIDDOMAIN_H

#include <QString>
#include <QStringList>

#include <array>

/**
 * The fluid domain of a CAD assembly, extracted by fluidx (third-party/fluidx) from a STEP
 * part kept in the project: the void between the bodies, closed by plugs at the openings,
 * cut into regions, of which those kept are the fluid. fluidx works in the STEP reader's
 * millimetres; what this gives STORM is in metres.
 *
 * Builds without fluidx (STORM_HAS_FLUIDX unset, as it needs OpenCASCADE 7.8) have none of
 * this but fluidDomainAvailable, and say so.
 */

/** Whether this build can extract fluid domains. */
bool fluidDomainAvailable();

#ifdef STORM_HAS_FLUIDX

#include <fluidx/extract.hpp>

struct SavedFluidDomain {
  // The port names, port_<opening>, written as ports/<name>.step
  QStringList ports;
  // A point inside the fluid, in metres, for snappyHexMesh's location in mesh
  bool hasLocation = false;
  std::array<double, 3> location{};
};

/**
 * Writes the fluid of result into directory as <name>.step, and each port of a kept region
 * (the faces where it meets an opening's plug) as ports/port_<opening>.step, a port of
 * several faces as one file. Returns false with error when the result has no fluid or a
 * file cannot be written.
 */
bool saveFluidDomain(const fluidx::Result &result, const QString &directory, const QString &name,
                     SavedFluidDomain *saved, QString *error);

/** A point inside the kept fluid, in fluidx's millimetres: just inside a port, along its
 *  normal, where that is in the fluid; else a region's centre or its bounding box's, if
 *  inside. False if none is. */
bool pointInsideFluid(const fluidx::Result &result, std::array<double, 3> *point);

#endif // STORM_HAS_FLUIDX

#endif // FLUIDDOMAIN_H
