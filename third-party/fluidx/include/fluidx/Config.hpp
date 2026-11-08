// Extraction configuration: what the user tells the library about a part.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "fluidx/Geometry.hpp"

namespace fluidx {

enum class Mode { Exact, Snappy };
enum class CapMethod { Auto, Planar, Fill, Disc };

std::string toString(Mode m);
std::string toString(CapMethod m);
std::optional<Mode> parseMode(const std::string& s);
std::optional<CapMethod> parseCapMethod(const std::string& s);

// One opening, given by a point near its rim plus the patch it becomes.
struct RimPoint {
  Point3 point;
  std::string patch;               // e.g. "inlet", "outlet"
  std::string type = "patch";      // snappy patch type: "patch" | "wall"
};

struct ExtractionConfig {
  std::optional<Point3> seed;      // point on or near one wetted face, inside the cavity
  std::vector<RimPoint> openings;  // empty is allowed with autoOpenings
  Mode mode = Mode::Exact;
  CapMethod cap = CapMethod::Auto;

  // Tolerances. Zero means "derive from the part": planarTolerance = 1e-4 * bbox diagonal,
  // linearDeflection = 1e-4 * bbox diagonal.
  double planarTolerance = 0.0;
  double discFactor = 1.08;        // disc radius = factor * fitted rim radius
  double featureAngleDeg = 30.0;   // dihedral angle above which an edge is "sharp"
  double cellSize = 0.0;           // snappy: minimum cell size the result must be leak-free at
  bool autoOpenings = false;       // run the auto-detection heuristic (suggestions only)

  // B-rep tessellation for the STL output (zero linear deflection = 1e-4 * bbox diagonal).
  double linearDeflection = 0.0;
  double angularDeflection = 0.1;  // radians

  std::string wallsName = "walls";
};

}  // namespace fluidx
