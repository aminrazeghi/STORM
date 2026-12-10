#pragma once
#include <array>
#include <vector>

#include "fluidx/model.hpp"
#include "fluidx/types.hpp"

namespace fluidx {

class Progress;

// Finds the open ends of cylindrical bores that lead out of the assembly.
//
// Bores are grouped from coaxial cylinder faces of equal radius (CAD exporters
// often split a cylinder in halves). For each end of a bore, rays are shot from
// inside the bore outward along its axis; the end counts as an opening when at
// least `ray_fraction` of them leave the assembly without hitting any body.
//
// `bodies` are the indices of the bodies taking part (empty = all closed bodies).
// Openings come back sorted by radius, largest first, with ids 0..n-1.
std::vector<Opening> detectOpenings(const Model& model, const std::vector<int>& bodies,
                                    const Settings& settings,
                                    const Progress* progress = nullptr);

// Builds the plug and inlet plane of an opening from its end geometry.
void makePlug(Opening& o, double end_depth_span, const Settings& s);

// An opening made from a user-defined plug (e.g. picked in a GUI).
Opening openingFromPlug(const Plug& plug, int id);

// Unit vectors across a plug's axis: {x, y}. x is the box width direction (or,
// for a cylinder, the direction OCCT uses for its seam); y = axis x x.
std::array<Vec3, 2> plugCrossAxes(const Plug& plug);

// A plug for the opening next to `point`, a point on a flat face around the
// opening (its rim or mouth face; `body` = the body it lies on, or -1 to search).
// The opening's outline is the hole nearest the point in a section of the bodies
// `plug_depth` inside that face. A round outline gives a cylinder plug, any other
// a box plug (the smallest rectangle around it); both grow by `plug_margin` and
// stick out by `plug_extension`. Throws std::runtime_error with the reason.
Plug plugAtPoint(const Model& model, const std::vector<int>& bodies, const Vec3& point,
                 const Settings& settings, int body = -1);

// A plug for every opening of a flat face, such as a grille's slots or a perforated plate's
// holes: `point` is anywhere on the face (`body` as for plugAtPoint). The openings are the
// holes of the section `plug_depth` inside the face whose centres lie within the face's
// outline, each plugged as plugAtPoint plugs one, in order across the face. Throws
// std::runtime_error with the reason when there are none.
std::vector<Plug> plugsOnFace(const Model& model, const std::vector<int>& bodies, const Vec3& point,
                              const Settings& settings, int body = -1);

}  // namespace fluidx
