#pragma once
#include <string>
#include <vector>

#include <TopoDS_Shape.hxx>

#include "fluidx/progress.hpp"

namespace fluidx {

struct GapFill {
  std::vector<TopoDS_Shape> fillers;
  std::vector<std::string> warnings;
};

// Builds solids that fill clearance gaps of up to `gap` between pairs of bodies:
// for each pair closer than `gap`, the common part of both bodies offset outward
// by gap/2. Subtracting them with the bodies seals the gaps without moving walls.
GapFill fillGaps(const std::vector<TopoDS_Shape>& bodies, double gap, const Progress* progress);

}  // namespace fluidx
