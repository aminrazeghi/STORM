#pragma once
#include <string>
#include <vector>

#include <TopoDS_Shape.hxx>

#include "fluidx/model.hpp"
#include "fluidx/types.hpp"

namespace fluidx {

class Progress;

// A face of a region that lies on an opening's inlet plane.
struct PortFace {
  int opening = -1;
  int region = -1;
  std::vector<int> faces;  // 0-based face indices within the region solid
  double area = 0;
  Vec3 centroid{};
  Vec3 outward_normal{};   // pointing out of the fluid
  TopoDS_Shape shape;      // the face(s)
};

// A connected piece of empty space inside the envelope.
struct Region {
  int id = -1;
  int lump = -1;          // index among all lumps of the void
  double volume = 0;
  double area = 0;
  BBox bbox;
  Vec3 center{};
  bool valid = true;
  std::vector<int> ports; // opening ids
  TopoDS_Shape shape;
};

struct DroppedRegion {
  double volume = 0;
  Vec3 center{};
  std::string reason;
};

struct Result {
  BBox envelope;
  std::vector<std::string> bodies_used;
  std::vector<Opening> openings;   // the openings that were plugged
  int lumps = 0;                   // solids in the void, including the exterior
  int exterior_lump = -1;
  int dropped_slivers = 0;
  std::vector<DroppedRegion> dropped;
  std::vector<int> leaking_openings;
  std::vector<Region> regions;     // internal regions, largest first
  std::vector<int> kept;           // region ids that make up the fluid
  std::vector<PortFace> port_faces;
  TopoDS_Shape fluid;              // a solid or a compound of the kept regions
  double fluid_volume = 0;
  std::vector<TopoDS_Shape> gap_fillers;  // solids added to seal gaps (close_gaps)
  std::vector<std::string> warnings;
  double seconds = 0;
};

// Indices of the bodies the job uses (closed and not excluded).
std::vector<int> selectBodies(const Model& model, const Job& job,
                              std::vector<std::string>* warnings = nullptr);

// Openings for the job: auto-detected (minus skip_openings) plus extra_plugs.
std::vector<Opening> jobOpenings(const Model& model, const Job& job,
                                 const Progress* progress = nullptr);

// Runs the boolean stage: envelope minus (bodies + plugs), then classifies the
// pieces into regions, ports and the kept fluid.
Result extract(const Model& model, const Job& job, const std::vector<Opening>& openings,
               const Progress* progress = nullptr);

// Convenience: load + detect + extract.
Result run(const Job& job, const Progress* progress = nullptr);

// Re-selects which regions form the fluid (e.g. after a user picks in the GUI)
// and rebuilds Result::fluid / fluid_volume / kept.
void keepRegions(Result& result, KeepMode mode, const std::vector<int>& ids = {});

}  // namespace fluidx
