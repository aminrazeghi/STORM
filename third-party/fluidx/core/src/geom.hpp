#pragma once
// Internal OCCT helpers.
#include <memory>
#include <optional>
#include <vector>

#include <Bnd_Box.hxx>
#include <Message_ProgressIndicator.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include "fluidx/progress.hpp"
#include "fluidx/types.hpp"

class IntCurvesFace_ShapeIntersector;

namespace fluidx::geom {

inline gp_Pnt pnt(const Vec3& v) { return {v[0], v[1], v[2]}; }
inline gp_Dir dir(const Vec3& v) { return {v[0], v[1], v[2]}; }
inline Vec3 vec(const gp_Pnt& p) { return {p.X(), p.Y(), p.Z()}; }
inline Vec3 vec(const gp_XYZ& p) { return {p.X(), p.Y(), p.Z()}; }
inline Vec3 vec(const gp_Dir& d) { return {d.X(), d.Y(), d.Z()}; }

// Plug geometry: frame (origin = base, Z = axis, X = width direction), solid,
// bounding box, and whether a point projects inside the plug's cross-section.
gp_Ax2 plugFrame(const Plug& p);
TopoDS_Shape plugSolid(const Plug& p);
BBox plugBounds(const Plug& p);
bool plugCovers(const Plug& p, const gp_Pnt& q, double tol = 0);

// Lowers OCCT's console messages to failures only (the STEP translators are chatty).
void quietOcct();

BBox bbox(const TopoDS_Shape& s, bool optimal = false);
Bnd_Box toBnd(const BBox& b);
double volume(const TopoDS_Shape& s);
double area(const TopoDS_Shape& s);
gp_Pnt centerOfMass(const TopoDS_Shape& s);

// true when the shape is a closed solid (or a compound of them) that BRepCheck accepts.
bool isValid(const TopoDS_Shape& s);
bool isClosedSolid(const TopoDS_Shape& solid);

// A point strictly inside a solid (nullopt if none was found).
std::optional<gp_Pnt> interiorPoint(const TopoDS_Shape& solid);

// true when p is inside (not on) the solid.
bool inside(const TopoDS_Shape& solid, const gp_Pnt& p, double tol = 1e-6);

// Ray queries against a fixed set of shapes, with per-shape box rejection.
class RayCaster {
 public:
  explicit RayCaster(const std::vector<TopoDS_Shape>& shapes, double tol = 1e-6);
  ~RayCaster();
  // true if the ray from p along d hits any shape within (0, maxLen].
  bool hits(const gp_Pnt& p, const gp_Dir& d, double maxLen);

  struct Cast {
    bool hit = false;
    bool startInside = false;  // odd number of crossings with some shape
  };
  // Casts the full ray (maxLen must reach past every shape) and also tells
  // whether p lies inside one of the shapes, by crossing parity.
  Cast cast(const gp_Pnt& p, const gp_Dir& d, double maxLen);

 private:
  struct Item;
  std::vector<std::unique_ptr<Item>> items_;
};

// Forwards OCCT algorithm progress to a fluidx::Progress, mapping
// [0,1] of the OCCT range onto [from, to].
class ProgressBridge : public Message_ProgressIndicator {
 public:
  ProgressBridge(const Progress* p, double from, double to, std::string stage)
      : p_(p), from_(from), to_(to), stage_(std::move(stage)) {}
  Standard_Boolean UserBreak() override { return p_ && p_->cancelled(); }
  void Show(const Message_ProgressScope&, const Standard_Boolean) override;

 private:
  const Progress* p_;
  double from_, to_;
  std::string stage_;
  double last_ = -1;
};

}  // namespace fluidx::geom
