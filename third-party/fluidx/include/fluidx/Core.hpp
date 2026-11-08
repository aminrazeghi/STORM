// Backend-independent pipeline pieces: opening matching, cap planning, validation
// policy and locationInMesh. Both backends call these; none of them touch a kernel.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "fluidx/Config.hpp"
#include "fluidx/Geometry.hpp"
#include "fluidx/Result.hpp"

namespace fluidx::core {

// A boundary loop of the wetted set, i.e. one opening, as a backend reports it.
struct LoopCandidate {
  std::vector<Point3> rim;   // ordered polyline, not repeated at the end
  Signature signature;       // area/centroid/normal of the cap that closes the loop
  double perimeter = 0.0;
  double diameter = 0.0;     // equivalent diameter from the rim's projected area
  PlaneFit fit;              // best-fit plane through the rim
};

// Builds a LoopCandidate from an ordered rim polyline. `outwardHint` is any vector
// known to point out of the fluid through this opening (for example the mean normal
// of the adjacent wetted triangles). The cap normal is oriented to agree with it;
// a zero hint keeps the Newell orientation of the rim as given.
LoopCandidate makeLoopCandidate(std::vector<Point3> rim, const Point3& outwardHint);

// Assigns each user rim point to the nearest loop candidate. A candidate can only
// be matched once; a rim point farther than maxDistance from every candidate is
// unmatched. Returns one entry per rim point: candidate index or -1, and the distance.
struct RimMatch {
  int candidate = -1;
  double distance = -1.0;
};
std::vector<RimMatch> matchRimPoints(const std::vector<LoopCandidate>& loops,
                                     const std::vector<RimPoint>& rims,
                                     double maxDistance);

// Decides which cap methods to attempt, in order, for one opening. An empty attempts
// list means the opening cannot be capped under the policy; `issues` explains why.
struct CapPlan {
  std::vector<CapMethod> attempts;
  std::vector<Issue> issues;
};
CapPlan planCap(CapMethod requested, double planarityDeviation, double planarTolerance, Mode mode);

// Validation policy: maps MeshDiagnostics to issues. Exact mode requires a closed
// manifold result with consistent orientation; snappy mode only warns.
void validateOutput(const MeshDiagnostics& diag, Mode mode, std::vector<Issue>& issues);

// Ensures the volume is positive; returns an error issue if the normals point inward.
void checkVolumeSign(const MeshDiagnostics& diag, std::vector<Issue>& issues);

// locationInMesh: the cap centroid moved into the domain along -normal by k * h for
// the first k that the closed fluid surface contains. h is the local size (for example
// the mean rim edge length). Returns nullopt if no candidate lies inside.
std::optional<Point3> locationInMesh(const TriangleMesh& closedFluid,
                                     const std::vector<Signature>& openingCaps,
                                     double localSize);

// Resolves zero-valued tolerances against the part's bounding-box diagonal.
struct ResolvedTolerances {
  double planarTolerance;
  double linearDeflection;
  double rimMatchDistance;   // max distance between a rim point and its loop
  double diagonal;
};
ResolvedTolerances resolveTolerances(const ExtractionConfig& config, double bboxDiagonal);

double equivalentDiameter(double area);

}  // namespace fluidx::core
