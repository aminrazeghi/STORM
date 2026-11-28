#pragma once
// Plain data types shared by every stage of the fluid-extraction pipeline.
// Nothing here depends on OCCT, so these can be passed freely through a GUI.

#include <array>
#include <limits>
#include <string>
#include <vector>

namespace fluidx {

using Vec3 = std::array<double, 3>;

struct BBox {
  Vec3 min{std::numeric_limits<double>::max(), std::numeric_limits<double>::max(),
           std::numeric_limits<double>::max()};
  Vec3 max{std::numeric_limits<double>::lowest(), std::numeric_limits<double>::lowest(),
           std::numeric_limits<double>::lowest()};
  bool valid() const { return min[0] <= max[0]; }
  void add(const Vec3& p) {
    for (int i = 0; i < 3; ++i) {
      if (p[i] < min[i]) min[i] = p[i];
      if (p[i] > max[i]) max[i] = p[i];
    }
  }
  void add(const BBox& b) {
    if (b.valid()) { add(b.min); add(b.max); }
  }
  double diagonal() const;
};

enum class PlugShape { Cylinder, Box };

// A solid that closes an opening. It starts at `base` (the inlet face, inside the
// opening) and runs `length` along `axis`, which points out of the cavity.
//   Cylinder: `radius`.
//   Box:      a `width` x `height` rectangle centred on the axis; `xdir` (normal to
//             the axis) is the width direction, axis x xdir the height direction.
struct Plug {
  Vec3 base{};
  Vec3 axis{0, 0, 1};
  double radius = 0;
  double length = 0;
  PlugShape shape = PlugShape::Cylinder;
  Vec3 xdir{1, 0, 0};
  double width = 0;
  double height = 0;

  bool isBox() const { return shape == PlugShape::Box; }
  // Half the largest extent across the axis (the radius for a cylinder).
  double reach() const;
};

struct Plane {
  Vec3 point{};
  Vec3 normal{0, 0, 1};  // points into the fluid
};

// An open end of a bore that leads out of the assembly (an inlet or outlet).
struct Opening {
  int id = -1;
  std::string body;           // body name
  int body_index = -1;
  std::vector<int> faces;     // 0-based face indices within the body
  std::string kind = "cylinder";  // "cylinder" (auto) or "user"
  Vec3 end_center{};
  Vec3 axis{0, 0, 1};         // pointing out of the part
  double radius = 0;
  double bore_length = 0;
  double ray_escape_fraction = 0;
  bool through = false;       // the bore is open at both ends (e.g. a bolt hole)
  Plug plug;
  Plane inlet_plane;
};

struct Settings {
  // plugs
  double plug_depth = 0.5;       // how far a plug reaches into the bore
  double plug_margin = 1.0;      // plug radius = bore radius + margin
  double plug_extension = 5.0;   // how far a plug sticks out of the part
  // opening detection
  int samples = 8;               // rays per ring when probing an opening
  double min_radius = 0.5;       // ignore smaller bores
  double max_radius = 0.0;       // ignore larger bores (0 = no limit)
  double ray_fraction = 0.6;     // fraction of rays that must escape
  // void construction
  double envelope_margin = 10.0; // bounding box margin around the assembly
  double fuzzy = 0.0;            // boolean fuzzy tolerance (closes tiny gaps)
  double close_gaps = 0.0;       // grow bodies by this much to seal gaps (0 = off)
  bool parallel = true;
  // result filtering
  double min_region_volume = 1.0;
  // output
  bool stl = true;
  double stl_deflection = 0.05;
  double stl_angle = 0.35;       // radians
  bool write_regions = true;
  bool write_ports = true;
};

enum class ExcludeMatch { Exact, Contains };

enum class KeepMode {
  Largest,  // largest region that touches a port (or largest overall if none)
  Ported,   // every region that touches a port
  All,      // every internal region
  Ids       // the regions listed in Job::keep_regions
};

struct Job {
  std::string cad;
  std::string out_dir;
  std::vector<std::string> exclude_bodies;
  ExcludeMatch exclude_match = ExcludeMatch::Exact;
  bool auto_openings = true;
  std::vector<int> skip_openings;
  std::vector<Plug> extra_plugs;
  KeepMode keep = KeepMode::Largest;
  std::vector<int> keep_regions;
  std::string fluid_name = "fluid";
  Settings settings;
};

const char* toString(KeepMode m);
const char* toString(PlugShape s);
PlugShape plugShapeFromString(const std::string& s);
KeepMode keepModeFromString(const std::string& s);

}  // namespace fluidx
