#ifndef VOFCHECKS_H
#define VOFCHECKS_H

#include "CheckMeshReport.h"
#include "solvers/EffectiveCase.h"
#include "solvers/Issue.h"

#include <QString>

/**
 * VoFChecks — what a volume-of-fluid case's settings cannot see alone, as they need the mesh:
 * whether its time step can grow past surface tension's capillary limit (Brackbill et al.:
 * dt < sqrt(rho_mean dx^3 / (2 pi sigma)) on the smallest cells), above which the interface
 * wobbles and a bubble rises too slowly (10% in Hysing's test case 1 at 10 ms steps against a
 * limit of 2.6 ms). Qt Core only.
 */
namespace VoFChecks {

// The newest checkMesh log's report of a case (logs/checkMesh-*.log), or an empty one; read
// again only when that log changes
CheckMeshReport latestMeshReport(const QString &caseDirectory);

// sqrt(rho_mean dx^3 / (2 pi sigma)); 0 without a surface tension or a cell size
double capillaryTimeStep(double meanDensity, double sigma, double cellSize);

// The largest step the solver may take: the smaller of maxDeltaT and maxCo dx / U, U the
// faster of a fall through the domain's height, sqrt(|g| H), and the speeds the case starts
// with (its initial velocity and its setFields regions'), as no flow is known before a run
double likelyLargestStep(const EffectiveCase &effective, const EffectiveRegion &region, const CheckMeshReport &mesh);

// A warning for each volume-of-fluid region whose step can pass the capillary limit
QList<Issue> check(const EffectiveCase &effective, const CheckMeshReport &mesh);

} // namespace VoFChecks

#endif // !VOFCHECKS_H
