#include "geom.hpp"

#include <algorithm>
#include <cmath>

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepGProp.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepTools.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <Message.hxx>
#include <Message_Messenger.hxx>
#include <Message_Printer.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Lin.hxx>

namespace fluidx {

double BBox::diagonal() const {
  if (!valid()) return 0;
  double s = 0;
  for (int i = 0; i < 3; ++i) s += (max[i] - min[i]) * (max[i] - min[i]);
  return std::sqrt(s);
}

const char* toString(KeepMode m) {
  switch (m) {
    case KeepMode::Largest: return "largest";
    case KeepMode::Ported: return "ported";
    case KeepMode::All: return "all";
    case KeepMode::Ids: return "ids";
  }
  return "largest";
}

KeepMode keepModeFromString(const std::string& s) {
  if (s == "ported" || s == "ports") return KeepMode::Ported;
  if (s == "all") return KeepMode::All;
  if (s == "ids") return KeepMode::Ids;
  return KeepMode::Largest;
}

double Plug::reach() const { return isBox() ? 0.5 * std::hypot(width, height) : radius; }

const char* toString(PlugShape s) { return s == PlugShape::Box ? "box" : "cylinder"; }

PlugShape plugShapeFromString(const std::string& s) {
  return s == "box" ? PlugShape::Box : PlugShape::Cylinder;
}

void Progress::check() const {
  if (cancelled_) throw Cancelled();
}

}  // namespace fluidx

namespace fluidx::geom {

gp_Ax2 plugFrame(const Plug& p) {
  const gp_Dir z = dir(p.axis);
  gp_Vec x(p.xdir[0], p.xdir[1], p.xdir[2]);
  x -= gp_Vec(z) * x.Dot(gp_Vec(z));
  if (x.Magnitude() < 1e-9) return gp_Ax2(pnt(p.base), z);
  return gp_Ax2(pnt(p.base), z, gp_Dir(x));
}

TopoDS_Shape plugSolid(const Plug& p) {
  const gp_Ax2 f = plugFrame(p);
  if (!p.isBox()) return BRepPrimAPI_MakeCylinder(f, p.radius, p.length).Solid();
  const gp_Pnt corner = f.Location().Translated(gp_Vec(f.XDirection()) * (-0.5 * p.width) +
                                                gp_Vec(f.YDirection()) * (-0.5 * p.height));
  return BRepPrimAPI_MakeBox(gp_Ax2(corner, f.Direction(), f.XDirection()), p.width, p.height, p.length).Solid();
}

BBox plugBounds(const Plug& p) {
  const gp_Ax2 f = plugFrame(p);
  const gp_Vec x(f.XDirection()), y(f.YDirection()), z(f.Direction());
  const double a = p.isBox() ? 0.5 * p.width : p.radius;
  const double b = p.isBox() ? 0.5 * p.height : p.radius;
  BBox box;
  for (int e = 0; e < 2; ++e)
    for (int i = -1; i <= 1; i += 2)
      for (int j = -1; j <= 1; j += 2)
        box.add(vec(f.Location().Translated(z * (e * p.length) + x * (i * a) + y * (j * b))));
  return box;
}

bool plugCovers(const Plug& p, const gp_Pnt& q, double tol) {
  const gp_Ax2 f = plugFrame(p);
  const gp_Vec d(f.Location(), q);
  const double u = d.Dot(gp_Vec(f.XDirection())), v = d.Dot(gp_Vec(f.YDirection()));
  if (!p.isBox()) return std::hypot(u, v) <= p.radius + tol;
  return std::abs(u) <= 0.5 * p.width + tol && std::abs(v) <= 0.5 * p.height + tol;
}

void quietOcct() {
  static const bool done = [] {
    const Handle(Message_Messenger)& m = Message::DefaultMessenger();
    for (Message_SequenceOfPrinters::Iterator it(m->Printers()); it.More(); it.Next())
      it.Value()->SetTraceLevel(Message_Fail);
    return true;
  }();
  (void)done;
}

BBox bbox(const TopoDS_Shape& s, bool optimal) {
  Bnd_Box b;
  if (optimal)
    BRepBndLib::AddOptimal(s, b, Standard_False, Standard_False);
  else
    BRepBndLib::Add(s, b);
  BBox r;
  if (b.IsVoid()) return r;
  double x0, y0, z0, x1, y1, z1;
  b.Get(x0, y0, z0, x1, y1, z1);
  r.min = {x0, y0, z0};
  r.max = {x1, y1, z1};
  return r;
}

Bnd_Box toBnd(const BBox& b) {
  Bnd_Box r;
  if (b.valid()) r.Update(b.min[0], b.min[1], b.min[2], b.max[0], b.max[1], b.max[2]);
  return r;
}

double volume(const TopoDS_Shape& s) {
  GProp_GProps p;
  BRepGProp::VolumeProperties(s, p);
  return p.Mass();
}

double area(const TopoDS_Shape& s) {
  GProp_GProps p;
  BRepGProp::SurfaceProperties(s, p);
  return p.Mass();
}

gp_Pnt centerOfMass(const TopoDS_Shape& s) {
  GProp_GProps p;
  BRepGProp::VolumeProperties(s, p);
  return p.CentreOfMass();
}

bool isValid(const TopoDS_Shape& s) {
  BRepCheck_Analyzer a(s, Standard_False);
  return a.IsValid();
}

bool isClosedSolid(const TopoDS_Shape& solid) {
  if (solid.ShapeType() != TopAbs_SOLID) return false;
  // Every edge must be shared by two faces (degenerated/seam edges excepted).
  TopTools_IndexedDataMapOfShapeListOfShape ef;
  TopExp::MapShapesAndAncestors(solid, TopAbs_EDGE, TopAbs_FACE, ef);
  if (ef.IsEmpty()) return false;
  for (int i = 1; i <= ef.Extent(); ++i) {
    const TopoDS_Edge& e = TopoDS::Edge(ef.FindKey(i));
    if (BRep_Tool::Degenerated(e)) continue;
    if (ef.FindFromIndex(i).Extent() < 2) return false;
  }
  return true;
}

bool inside(const TopoDS_Shape& solid, const gp_Pnt& p, double tol) {
  BRepClass3d_SolidClassifier c(solid, p, tol);
  return c.State() == TopAbs_IN;
}

std::optional<gp_Pnt> interiorPoint(const TopoDS_Shape& solid) {
  const double diag = bbox(solid).diagonal();
  if (diag <= 0) return std::nullopt;
  const double steps[] = {1e-3, 1e-4, 1e-2, 1e-5};
  // Prefer large faces: a point near a big face is less likely to be in a thin sliver.
  std::vector<std::pair<double, TopoDS_Face>> faces;
  for (TopExp_Explorer ex(solid, TopAbs_FACE); ex.More(); ex.Next()) {
    const TopoDS_Face& f = TopoDS::Face(ex.Current());
    faces.emplace_back(area(f), f);
  }
  std::sort(faces.begin(), faces.end(),
            [](const auto& a, const auto& b) { return a.first > b.first; });
  int tried = 0;
  for (const auto& [a, f] : faces) {
    if (++tried > 12) break;
    double u0, u1, v0, v1;
    BRepTools::UVBounds(f, u0, u1, v0, v1);
    BRepTopAdaptor_FClass2d cls(f, 1e-7);
    BRepGProp_Face gf(f);
    const double fr[] = {0.5, 0.3, 0.7, 0.2, 0.8};
    for (double fu : fr) {
      for (double fv : fr) {
        const double u = u0 + fu * (u1 - u0), v = v0 + fv * (v1 - v0);
        if (cls.Perform(gp_Pnt2d(u, v)) != TopAbs_IN) continue;
        gp_Pnt p;
        gp_Vec n;
        gf.Normal(u, v, p, n);  // outward for a correctly oriented solid
        if (n.Magnitude() < 1e-12) continue;
        n.Normalize();
        for (double s : steps) {
          gp_Pnt q = p.Translated(-n * (s * diag));
          if (inside(solid, q)) return q;
        }
      }
    }
  }
  return std::nullopt;
}

struct RayCaster::Item {
  Bnd_Box box;
  IntCurvesFace_ShapeIntersector isect;
};

RayCaster::RayCaster(const std::vector<TopoDS_Shape>& shapes, double tol) {
  for (const auto& s : shapes) {
    auto it = std::make_unique<Item>();
    BRepBndLib::Add(s, it->box);
    it->box.Enlarge(tol * 10);
    it->isect.Load(s, tol);
    items_.push_back(std::move(it));
  }
}

RayCaster::~RayCaster() = default;

bool RayCaster::hits(const gp_Pnt& p, const gp_Dir& d, double maxLen) {
  gp_Lin line(p, d);
  for (auto& it : items_) {
    if (it->box.IsOut(line)) continue;
    it->isect.Perform(line, 1e-9, maxLen);
    if (it->isect.IsDone() && it->isect.NbPnt() > 0) return true;
  }
  return false;
}

RayCaster::Cast RayCaster::cast(const gp_Pnt& p, const gp_Dir& d, double maxLen) {
  Cast c;
  gp_Lin line(p, d);
  for (auto& it : items_) {
    if (it->box.IsOut(line)) continue;
    it->isect.Perform(line, 1e-9, maxLen);
    if (!it->isect.IsDone() || it->isect.NbPnt() == 0) continue;
    c.hit = true;
    if (it->isect.NbPnt() % 2 == 1) {
      c.startInside = true;
      break;
    }
  }
  return c;
}

void ProgressBridge::Show(const Message_ProgressScope&, const Standard_Boolean) {
  if (!p_) return;
  const double pos = GetPosition();
  if (pos - last_ < 0.01 && pos < 1.0) return;
  last_ = pos;
  p_->report(from_ + (to_ - from_) * pos, stage_);
}

}  // namespace fluidx::geom
