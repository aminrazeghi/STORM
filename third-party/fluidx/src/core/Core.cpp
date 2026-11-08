#include "fluidx/Core.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

namespace fluidx::core {

namespace {
constexpr double kPi = 3.14159265358979323846;

double distanceToPolyline(const Point3& p, const std::vector<Point3>& poly) {
  double best = std::numeric_limits<double>::infinity();
  const std::size_t n = poly.size();
  for (std::size_t i = 0; i < n; ++i) {
    const Point3& a = poly[i];
    const Point3& b = poly[(i + 1) % n];
    const Point3 ab = b - a;
    const double len2 = dot(ab, ab);
    double t = len2 > 0.0 ? dot(p - a, ab) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    best = std::min(best, distance(p, a + ab * t));
  }
  return best;
}

Issue makeIssue(Issue::Severity s, std::string msg, std::optional<Point3> where = std::nullopt) {
  Issue i;
  i.severity = s;
  i.message = std::move(msg);
  i.location = where;
  return i;
}
}  // namespace

double equivalentDiameter(double area) {
  return area > 0.0 ? 2.0 * std::sqrt(area / kPi) : 0.0;
}

LoopCandidate makeLoopCandidate(std::vector<Point3> rim, const Point3& outwardHint) {
  LoopCandidate lc;
  lc.rim = std::move(rim);
  const std::size_t n = lc.rim.size();
  if (n < 3) return lc;

  // Newell's method: area-vector of a (possibly non-planar) closed polygon.
  Point3 areaVec;
  Point3 centroid;
  for (std::size_t i = 0; i < n; ++i) {
    const Point3& a = lc.rim[i];
    const Point3& b = lc.rim[(i + 1) % n];
    areaVec = areaVec + cross(a, b);
    centroid = centroid + a;
    lc.perimeter += distance(a, b);
  }
  centroid = centroid * (1.0 / static_cast<double>(n));
  Point3 normal = normalized(areaVec * 0.5);
  if (dot(normal, outwardHint) < 0.0) normal = normal * -1.0;

  lc.fit = fitPlane(lc.rim);
  if (dot(lc.fit.normal, normal) < 0.0) lc.fit.normal = lc.fit.normal * -1.0;

  lc.signature.centroid = centroid;
  lc.signature.area = 0.5 * norm(areaVec);
  lc.signature.normal = normal;
  lc.diameter = equivalentDiameter(lc.signature.area);
  return lc;
}

std::vector<RimMatch> matchRimPoints(const std::vector<LoopCandidate>& loops,
                                     const std::vector<RimPoint>& rims,
                                     double maxDistance) {
  std::vector<RimMatch> result(rims.size());

  // All (rim point, loop) pairs, closest first, so a greedy assignment is stable.
  struct Pair {
    double d;
    std::size_t rim;
    int loop;
  };
  std::vector<Pair> pairs;
  for (std::size_t r = 0; r < rims.size(); ++r) {
    for (std::size_t l = 0; l < loops.size(); ++l) {
      pairs.push_back({distanceToPolyline(rims[r].point, loops[l].rim), r, static_cast<int>(l)});
    }
  }
  std::stable_sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.d < b.d; });

  std::vector<bool> loopTaken(loops.size(), false);
  std::vector<bool> rimDone(rims.size(), false);
  for (const auto& p : pairs) {
    if (rimDone[p.rim] || loopTaken[p.loop]) continue;
    if (p.d > maxDistance) continue;
    rimDone[p.rim] = true;
    loopTaken[p.loop] = true;
    result[p.rim] = {p.loop, p.d};
  }
  return result;
}

CapPlan planCap(CapMethod requested, double planarityDeviation, double planarTolerance, Mode mode) {
  CapPlan plan;
  const bool planar = planarityDeviation <= planarTolerance;
  const std::string dev = std::to_string(planarityDeviation);

  switch (requested) {
    case CapMethod::Planar:
      if (planar) {
        plan.attempts = {CapMethod::Planar};
      } else {
        plan.issues.push_back(makeIssue(Issue::Severity::Error,
            "cap 'planar' requested but the rim deviates " + dev + " from its best-fit plane (tolerance " +
            std::to_string(planarTolerance) + ")"));
      }
      break;

    case CapMethod::Fill:
      plan.attempts = {CapMethod::Fill};
      break;

    case CapMethod::Disc:
      if (mode == Mode::Exact) {
        plan.issues.push_back(makeIssue(Issue::Severity::Error,
            "cap 'disc' is not allowed in exact mode; use snappy mode or a different cap method"));
      } else {
        plan.attempts = {CapMethod::Disc};
      }
      break;

    case CapMethod::Auto:
      if (planar) {
        plan.attempts = {CapMethod::Planar};
      } else {
        plan.attempts = {CapMethod::Fill};
        if (mode == Mode::Snappy) {
          plan.attempts.push_back(CapMethod::Disc);
        }
      }
      break;
  }
  return plan;
}

void checkVolumeSign(const MeshDiagnostics& diag, std::vector<Issue>& issues) {
  if (!(diag.volume > 0.0)) {
    issues.push_back(makeIssue(Issue::Severity::Error,
        "enclosed volume is not positive (" + std::to_string(diag.volume) + "); normals may point inward"));
  }
}

void validateOutput(const MeshDiagnostics& diag, Mode mode, std::vector<Issue>& issues) {
  const auto sev = mode == Mode::Exact ? Issue::Severity::Error : Issue::Severity::Warning;
  if (diag.openEdges > 0) {
    issues.push_back(makeIssue(sev, "open (naked) edges: " + std::to_string(diag.openEdges)));
  }
  if (diag.nonManifoldEdges > 0) {
    issues.push_back(makeIssue(sev, "non-manifold edges: " + std::to_string(diag.nonManifoldEdges)));
  }
  if (diag.orientationConflicts > 0) {
    issues.push_back(makeIssue(sev, "inconsistent orientation at " + std::to_string(diag.orientationConflicts) + " edges"));
  }
  if (diag.degenerateTriangles > 0) {
    issues.push_back(makeIssue(Issue::Severity::Warning, "degenerate triangles: " + std::to_string(diag.degenerateTriangles)));
  }
  checkVolumeSign(diag, issues);
}

std::optional<Point3> locationInMesh(const TriangleMesh& closedFluid,
                                     const std::vector<Signature>& openingCaps,
                                     double localSize) {
  if (localSize <= 0.0) return std::nullopt;
  static const double kFractions[] = {0.05, 0.1, 0.2, 0.3};
  for (const auto& cap : openingCaps) {
    for (double k : kFractions) {
      const Point3 probe = cap.centroid - cap.normal * (k * localSize);
      if (pointInsideClosedMesh(closedFluid, probe)) return probe;
    }
  }
  return std::nullopt;
}

ResolvedTolerances resolveTolerances(const ExtractionConfig& config, double bboxDiagonal) {
  ResolvedTolerances t;
  t.diagonal = bboxDiagonal;
  t.planarTolerance = config.planarTolerance > 0.0 ? config.planarTolerance : 1e-4 * bboxDiagonal;
  t.linearDeflection = config.linearDeflection > 0.0 ? config.linearDeflection : 1e-4 * bboxDiagonal;
  t.rimMatchDistance = 0.02 * bboxDiagonal;
  return t;
}

}  // namespace fluidx::core
