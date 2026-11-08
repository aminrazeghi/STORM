// Mesh backend: STL input -> wetted triangles by flood fill -> caps -> validation -> outputs.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "fluidx/Core.hpp"
#include "fluidx/Extractor.hpp"
#include "../core/Backends.hpp"
#include "Caps.hpp"
#include "Topology.hpp"
#include "VtkIo.hpp"

namespace fluidx {

namespace {

using Clock = std::chrono::steady_clock;

// Dihedral threshold for tangent (filleted) rims, used only when no sharp rim is found.
constexpr double kSmoothRimAngleDeg = 0.5;

Issue issue(Issue::Severity s, std::string msg, std::optional<Point3> where = std::nullopt) {
  Issue i;
  i.severity = s;
  i.message = std::move(msg);
  i.location = where;
  return i;
}

double bboxDiagonal(const TriangleMesh& m) {
  if (m.points.empty()) return 0.0;
  Point3 lo = m.points.front(), hi = m.points.front();
  for (const auto& p : m.points) {
    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
  }
  return distance(lo, hi);
}

// Everything the pipeline learns before capping.
struct Analysis {
  TriangleMesh solid;                        // input, outward normals of the solid
  mesh_detail::Topology topo;
  core::ResolvedTolerances tol{};
  std::vector<char> wetted;                  // per input triangle
  std::vector<mesh_detail::Tri> wall;        // wetted triangles, fluid-outward
  std::vector<std::vector<std::uint32_t>> loopsCap;  // per opening, cap order (= reversed wall loop)
  std::vector<core::LoopCandidate> candidates;       // per opening
  std::vector<core::RimMatch> matches;               // per configured rim point
  std::vector<std::string> names;                    // per opening
  std::vector<std::string> types;                    // per opening
  std::vector<bool> matched;                         // per opening
  double maxRimDistance = 0.0;
};

// Distance from the user's rim point to opening l, or -1 if no rim point matched it.
double matchDistanceFor(const Analysis& a, std::size_t l) {
  for (const auto& m : a.matches) {
    if (m.candidate == static_cast<int>(l)) return m.distance;
  }
  return -1.0;
}

class MeshFluidExtractor final : public IFluidExtractor {
 public:
  explicit MeshFluidExtractor(std::filesystem::path input) : inputPath(std::move(input)) {}

  ExtractionResult extract(const ExtractionConfig& config, const std::filesystem::path& outDir) override;
  ExtractionResult detectOpenings(const ExtractionConfig& config) override;
  std::string backendName() const override { return "mesh"; }

 private:
  bool analyze(const ExtractionConfig& config, ExtractionResult& res, Analysis& a);
  std::filesystem::path inputPath;
};

bool MeshFluidExtractor::analyze(const ExtractionConfig& config, ExtractionResult& res, Analysis& a) {
  const auto t0 = Clock::now();
  auto error = [&res](std::string msg, std::optional<Point3> where = std::nullopt) {
    res.issues.push_back(issue(Issue::Severity::Error, std::move(msg), where));
  };

  if (!config.seed) {
    error("missing seed point: the config must give a point on or near a wetted face");
    return false;
  }
  if (config.openings.empty() && !config.autoOpenings) {
    error("no openings given: provide rim points in the config or enable autoOpenings");
    return false;
  }

  std::string readError;
  if (!mesh_detail::readStlWithVtk(inputPath.string(), a.solid, readError)) {
    error(readError);
    return false;
  }
  res.report.timingsSeconds["read"] = std::chrono::duration<double>(Clock::now() - t0).count();

  const double diag = bboxDiagonal(a.solid);
  a.tol = core::resolveTolerances(config, diag);
  a.maxRimDistance = 0.1 * diag;  // a rim point may lie this far from its loop

  a.topo = mesh_detail::buildTopology(a.solid, config.featureAngleDeg);
  if (a.topo.openEdges > 0) {
    res.issues.push_back(issue(Issue::Severity::Warning,
        "input STL is not closed: " + std::to_string(a.topo.openEdges) + " open edges; the flood fill may leak"));
  }
  if (a.topo.nonManifoldEdges > 0) {
    res.issues.push_back(issue(Issue::Severity::Warning,
        "input STL has " + std::to_string(a.topo.nonManifoldEdges) + " non-manifold edges"));
  }

  // Barrier: chains of sharp convex-on-solid edges nearest to the rim points.
  std::vector<Point3> rimPoints;
  for (const auto& r : config.openings) rimPoints.push_back(r.point);

  std::vector<char> barrier;
  if (config.openings.empty()) {
    // Auto-detection only: every sharp convex edge is a candidate rim (suggestions).
    barrier.assign(a.topo.edges.size(), 0);
    for (std::size_t i = 0; i < a.topo.edges.size(); ++i) {
      barrier[i] = a.topo.edges[i].sharp && a.topo.edges[i].convex ? 1 : 0;
    }
  } else {
    const auto br = mesh_detail::selectBarrier(a.solid, a.topo, rimPoints, a.maxRimDistance,
                                               kSmoothRimAngleDeg);
    barrier = br.barrier;
    for (std::size_t r = 0; r < config.openings.size(); ++r) {
      const double d = br.rimDistance[r];
      if (d < 0.0 || d > a.maxRimDistance) {
        error("rim point for patch '" + config.openings[r].patch + "' is " + std::to_string(d) +
                  " from the nearest sharp convex rim edge (limit " + std::to_string(a.maxRimDistance) +
                  "); the rim must be sharp (feature angle " + std::to_string(config.featureAngleDeg) + " deg)",
              config.openings[r].point);
      }
    }
    if (res.hasErrors()) return false;
  }

  const int seedTri = mesh_detail::nearestTriangle(a.solid, *config.seed);
  if (seedTri < 0) {
    error("could not locate the seed on the surface", config.seed);
    return false;
  }

  a.wetted = mesh_detail::floodFill(a.topo, seedTri, barrier);
  std::size_t wettedCount = 0;
  for (std::size_t t = 0; t < a.wetted.size(); ++t) {
    if (!a.wetted[t]) continue;
    ++wettedCount;
    const auto& tri = a.solid.triangles[t];
    // Solid normals point into the cavity on the wetted wall; flip for fluid-outward.
    a.wall.push_back({tri[0], tri[2], tri[1]});
  }
  res.report.wettedFaceCount = static_cast<int>(wettedCount);
  if (wettedCount == 0) {
    error("wetted set is empty: the seed did not reach any face", config.seed);
    return false;
  }

  TriangleMesh wallMesh;
  wallMesh.points = a.solid.points;
  wallMesh.triangles = a.wall;
  const auto loops = boundaryLoops(wallMesh);
  if (loops.empty()) {
    error("wetted set has no boundary: the flood fill reached the whole surface (rim not found)");
    return false;
  }

  // Each opening: reverse of the wall loop (caps close the loop with opposite edges).
  for (const auto& loop : loops) {
    std::vector<std::uint32_t> cap(loop.rbegin(), loop.rend());
    std::vector<Point3> rim;
    rim.reserve(cap.size());
    for (auto v : cap) rim.push_back(a.solid.points[v]);
    a.candidates.push_back(core::makeLoopCandidate(rim, Point3{}));
    a.loopsCap.push_back(std::move(cap));
  }

  a.matches = core::matchRimPoints(a.candidates, config.openings, a.maxRimDistance);
  a.names.assign(loops.size(), "");
  a.types.assign(loops.size(), "patch");
  a.matched.assign(loops.size(), false);
  for (std::size_t r = 0; r < config.openings.size(); ++r) {
    if (a.matches[r].candidate < 0) {
      error("rim point for patch '" + config.openings[r].patch +
                "' does not lie on any opening of the wetted set (the flood fill may not have reached it)",
            config.openings[r].point);
      continue;
    }
    const auto l = static_cast<std::size_t>(a.matches[r].candidate);
    if (a.matched[l]) {
      error("two rim points map to the same opening (patch '" + config.openings[r].patch + "')",
            config.openings[r].point);
      continue;
    }
    a.matched[l] = true;
    a.names[l] = config.openings[r].patch;
    a.types[l] = config.openings[r].type;
  }
  for (std::size_t l = 0; l < loops.size(); ++l) {
    if (!a.matched[l]) {
      a.names[l] = "opening_" + std::to_string(l);
      res.issues.push_back(issue(Issue::Severity::Warning,
          "opening loop " + std::to_string(l) + " has no rim point; it is capped as '" + a.names[l] +
              "' (check the seed and rim points)",
          a.candidates[l].signature.centroid));
    }
  }
  res.report.timingsSeconds["analyze"] = std::chrono::duration<double>(Clock::now() - t0).count();
  return !res.hasErrors();
}

ExtractionResult MeshFluidExtractor::detectOpenings(const ExtractionConfig& config) {
  ExtractionResult res;
  res.report.backend = "mesh";
  res.report.mode = toString(config.mode);
  Analysis a;
  if (!analyze(config, res, a)) return res;

  for (std::size_t l = 0; l < a.candidates.size(); ++l) {
    const auto& c = a.candidates[l];
    OpeningInfo o;
    o.id = static_cast<int>(l);
    o.name = a.names[l];
    o.type = a.types[l];
    o.perimeter = c.perimeter;
    o.diameter = c.diameter;
    o.planarityDeviation = c.fit.maxDeviation;
    o.centroid = c.signature.centroid;
    o.normal = c.signature.normal;
    o.signature = c.signature;
    o.matchDistance = matchDistanceFor(a, l);
    o.suggestedOnly = !a.matched[l];
    o.confidence = a.matched[l] ? 1.0 : (c.fit.maxDeviation <= a.tol.planarTolerance ? 0.9 : 0.5);
    res.openings.push_back(o);
  }
  res.report.volume = 0.0;
  res.ok = true;
  return res;
}

ExtractionResult MeshFluidExtractor::extract(const ExtractionConfig& config, const std::filesystem::path& outDir) {
  const auto tStart = Clock::now();
  ExtractionResult res;
  res.report.backend = "mesh";
  res.report.mode = toString(config.mode);

  Analysis a;
  if (!analyze(config, res, a)) {
    res.ok = false;
    return res;
  }

  // Output point array: solid points, then any points created by caps.
  std::vector<Point3> points = a.solid.points;
  std::vector<std::vector<mesh_detail::Tri>> capTris(a.candidates.size());

  for (std::size_t l = 0; l < a.candidates.size(); ++l) {
    const auto& cand = a.candidates[l];
    const auto& cap = a.loopsCap[l];
    const auto plan = core::planCap(config.cap, cand.fit.maxDeviation, a.tol.planarTolerance, config.mode);
    res.issues.insert(res.issues.end(), plan.issues.begin(), plan.issues.end());
    if (!plan.issues.empty() && std::any_of(plan.issues.begin(), plan.issues.end(), [](const Issue& i) {
          return i.severity == Issue::Severity::Error; })) {
      res.ok = false;
      return res;
    }

    bool capped = false;
    for (CapMethod method : plan.attempts) {
      if (method == CapMethod::Planar) {
        std::vector<mesh_detail::Tri> local;
        if (mesh_detail::planarCap(cand.rim, cand.signature.normal, local)) {
          for (auto& t : local) {
            capTris[l].push_back({cap[t[0]], cap[t[1]], cap[t[2]]});
          }
          capped = true;
        }
      } else if (method == CapMethod::Fill) {
        const auto fill = mesh_detail::fillHole(a.solid.points, a.wall, cap);
        if (!fill.ok) {
          res.issues.push_back(issue(Issue::Severity::Warning,
              "fill failed for opening '" + a.names[l] + "': " + fill.error));
          continue;
        }
        // Reject oscillating fills: cap area must be comparable to the projected rim area.
        double capArea = 0.0;
        const auto base = static_cast<std::uint32_t>(points.size());
        auto mapIdx = [&](std::uint32_t v) -> std::uint32_t {
          return v < a.solid.points.size() ? v : base + (v - static_cast<std::uint32_t>(a.solid.points.size()));
        };
        for (const auto& t : fill.tris) {
          const Point3 pa = t[0] < a.solid.points.size() ? a.solid.points[t[0]] : fill.newPoints[t[0] - a.solid.points.size()];
          const Point3 pb = t[1] < a.solid.points.size() ? a.solid.points[t[1]] : fill.newPoints[t[1] - a.solid.points.size()];
          const Point3 pc = t[2] < a.solid.points.size() ? a.solid.points[t[2]] : fill.newPoints[t[2] - a.solid.points.size()];
          capArea += 0.5 * norm(cross(pb - pa, pc - pa));
        }
        const double projected = cand.signature.area;
        if (projected > 0.0 && (capArea > 3.0 * projected || capArea < 0.9 * projected)) {
          res.issues.push_back(issue(Issue::Severity::Warning,
              "fill for opening '" + a.names[l] + "' rejected: area " + std::to_string(capArea) +
                  " vs projected rim area " + std::to_string(projected) + " (possible oscillation)"));
          continue;
        }
        points.insert(points.end(), fill.newPoints.begin(), fill.newPoints.end());
        for (const auto& t : fill.tris) {
          capTris[l].push_back({mapIdx(t[0]), mapIdx(t[1]), mapIdx(t[2])});
        }
        capped = true;
      } else if (method == CapMethod::Disc) {
        const double rimRadius = [&]() {
          double r = 0.0;
          for (const auto& p : cand.rim) r = std::max(r, distance(p, cand.fit.centroid));
          return r;
        }();
        const auto base = static_cast<std::uint32_t>(points.size());
        std::vector<Point3> discPts;
        std::vector<mesh_detail::Tri> discT;
        const int segments = static_cast<int>(std::max<std::size_t>(48, cand.rim.size()));
        mesh_detail::discCap(cand.signature.centroid, cand.signature.normal,
                             config.discFactor * rimRadius, segments, base, discPts, discT);
        points.insert(points.end(), discPts.begin(), discPts.end());
        capTris[l] = discT;
        res.issues.push_back(issue(Issue::Severity::Warning,
            "opening '" + a.names[l] + "' capped with an oversized disc (snappy mode only; not watertight)",
            cand.signature.centroid));
        capped = true;
      }
      if (capped) {
        OpeningInfo o;
        o.id = static_cast<int>(l);
        o.name = a.names[l];
        o.type = a.types[l];
        o.methodUsed = method;
        o.diameter = cand.diameter;
        o.perimeter = cand.perimeter;
        o.planarityDeviation = cand.fit.maxDeviation;
        o.centroid = cand.signature.centroid;
        o.normal = cand.signature.normal;
        o.signature = cand.signature;
        o.matchDistance = matchDistanceFor(a, l);
        res.openings.push_back(o);
        break;
      }
    }
    if (!capped) {
      res.issues.push_back(issue(Issue::Severity::Error,
          "could not cap opening '" + a.names[l] + "' with the requested method", cand.signature.centroid));
      res.ok = false;
      return res;
    }
  }

  // Closed fluid surface = wetted walls + caps.
  TriangleMesh closed;
  closed.points = points;
  closed.triangles = a.wall;
  for (const auto& ct : capTris) closed.triangles.insert(closed.triangles.end(), ct.begin(), ct.end());

  const auto diag = diagnoseMesh(closed);
  core::validateOutput(diag, config.mode, res.issues);

  res.report.watertight = diag.watertight;
  res.report.manifold = diag.manifold;
  res.report.consistentOrientation = diag.consistentOrientation;
  res.report.volume = diag.volume;
  res.report.area = diag.area;

  // locationInMesh: inside the closed surface, using the caps' signatures.
  std::vector<Signature> caps;
  double h = 0.0;
  for (const auto& c : a.candidates) {
    caps.push_back(c.signature);
    const double meanEdge = c.rim.empty() ? 0.0 : c.perimeter / static_cast<double>(c.rim.size());
    h = h == 0.0 ? meanEdge : std::min(h, meanEdge);
  }
  res.report.locationInMesh = core::locationInMesh(closed, caps, h);
  if (!res.report.locationInMesh) {
    res.issues.push_back(issue(Issue::Severity::Error, "could not place locationInMesh inside the fluid surface"));
  }

  res.report.timingsSeconds["cap_and_validate"] =
      std::chrono::duration<double>(Clock::now() - tStart).count();

  res.ok = !res.hasErrors();
  if (!res.ok) return res;

  // Outputs: multi-solid STL with `walls` plus one solid per opening.
  std::filesystem::create_directories(outDir);
  std::vector<NamedSolid> solids;
  solids.push_back({config.wallsName, a.wall});
  for (std::size_t l = 0; l < a.candidates.size(); ++l) {
    solids.push_back({a.names[l], capTris[l]});
  }
  {
    std::set<std::string> seen;
    for (const auto& s : solids) {
      if (!seen.insert(s.name).second) {
        res.issues.push_back(issue(Issue::Severity::Error, "duplicate solid name in STL output: " + s.name));
        res.ok = false;
      }
    }
    if (!res.ok) return res;
  }
  res.stlPath = outDir / "fluid.stl";
  writeMultiSolidAsciiStl(*res.stlPath, points, solids);

  res.reportPath = outDir / "report.json";
  {
    std::ofstream out(*res.reportPath);
    out << res.toJson();
  }
  return res;
}

}  // namespace

std::unique_ptr<IFluidExtractor> createMeshExtractor(const std::filesystem::path& input) {
  return std::make_unique<MeshFluidExtractor>(input);
}

}  // namespace fluidx
