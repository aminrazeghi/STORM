// Extraction results: openings, report, issues and output paths.
#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "fluidx/Config.hpp"
#include "fluidx/Geometry.hpp"

namespace fluidx {

struct Issue {
  enum class Severity { Info, Warning, Error };
  Severity severity = Severity::Info;
  std::string message;
  std::optional<Point3> location;
};

struct OpeningInfo {
  int id = -1;
  std::string name;                // patch name
  std::string type = "patch";
  CapMethod methodUsed = CapMethod::Planar;
  double diameter = 0.0;           // equivalent diameter from the cap area
  double perimeter = 0.0;
  double planarityDeviation = 0.0; // max distance of rim points from the best-fit plane
  Point3 centroid;
  Point3 normal;                   // outward from the fluid, i.e. pointing out of the domain
  Signature signature;
  double matchDistance = -1.0;     // distance to the user's rim point; -1 if auto-detected only
  bool suggestedOnly = false;      // true for auto-detected openings not confirmed by the user
  double confidence = 1.0;         // 0..1, meaningful for suggestions
};

struct Report {
  std::string backend;             // "brep" | "mesh"
  std::string mode;                // "exact" | "snappy"
  int wettedFaceCount = 0;         // B-rep faces or mesh triangles, depending on backend
  double volume = 0.0;
  double area = 0.0;
  bool watertight = false;
  bool manifold = false;
  bool consistentOrientation = false;
  std::optional<Point3> locationInMesh;
  std::map<std::string, double> timingsSeconds;
};

struct ExtractionResult {
  bool ok = false;                 // false if any Error issue was raised
  std::vector<Issue> issues;
  std::vector<OpeningInfo> openings;
  std::optional<std::filesystem::path> stlPath;   // multi-solid ASCII STL
  std::optional<std::filesystem::path> brepPath;  // exact mode, B-rep backend
  std::optional<std::filesystem::path> stepPath;  // exact mode, B-rep backend
  std::optional<std::filesystem::path> reportPath;
  Report report;

  bool hasErrors() const;
  std::string toJson() const;
};

}  // namespace fluidx
