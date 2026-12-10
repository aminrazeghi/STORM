// Plugs made from a picked point: the opening next to a point on a flat face.
#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepGProp.hxx>
#include <BRepGProp_Face.hxx>
#include <GProp_GProps.hxx>
#include <BRepTools.hxx>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>
#include <ElSLib.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Wire.hxx>
#include <BRep_Tool.hxx>
#include <gp_Circ.hxx>
#include <gp_Pln.hxx>

#include "fluidx/openings.hpp"
#include "geom.hpp"

namespace fluidx {
namespace {

struct P2 {
  double u, v;
};

double cross(const P2& o, const P2& a, const P2& b) { return (a.u - o.u) * (b.v - o.v) - (a.v - o.v) * (b.u - o.u); }

std::vector<P2> convexHull(std::vector<P2> p) {
  std::sort(p.begin(), p.end(), [](const P2& a, const P2& b) { return a.u < b.u || (a.u == b.u && a.v < b.v); });
  if (p.size() < 3) return p;
  std::vector<P2> h(2 * p.size());
  size_t k = 0;
  for (size_t i = 0; i < p.size(); ++i) {
    while (k >= 2 && cross(h[k - 2], h[k - 1], p[i]) <= 0) --k;
    h[k++] = p[i];
  }
  for (size_t i = p.size() - 1, t = k + 1; i > 0; --i) {
    while (k >= t && cross(h[k - 2], h[k - 1], p[i - 1]) <= 0) --k;
    h[k++] = p[i - 1];
  }
  h.resize(k - 1);
  return h;
}

// Smallest-area rectangle around a convex polygon: one side lies on a hull edge.
struct Rect {
  double cu = 0, cv = 0;  // centre
  double du = 1, dv = 0;  // width direction (unit)
  double w = 0, h = 0;
};

Rect minAreaRect(const std::vector<P2>& hull) {
  Rect best;
  double bestArea = -1;
  for (size_t i = 0; i < hull.size(); ++i) {
    const P2& a = hull[i];
    const P2& b = hull[(i + 1) % hull.size()];
    double du = b.u - a.u, dv = b.v - a.v;
    const double n = std::hypot(du, dv);
    if (n < 1e-12) continue;
    du /= n;
    dv /= n;
    double s0 = 1e300, s1 = -1e300, t0 = 1e300, t1 = -1e300;
    for (const P2& p : hull) {
      const double s = p.u * du + p.v * dv, t = -p.u * dv + p.v * du;
      s0 = std::min(s0, s); s1 = std::max(s1, s);
      t0 = std::min(t0, t); t1 = std::max(t1, t);
    }
    const double area = (s1 - s0) * (t1 - t0);
    if (bestArea < 0 || area < bestArea - 1e-9) {
      bestArea = area;
      const double sc = 0.5 * (s0 + s1), tc = 0.5 * (t0 + t1);
      best = {sc * du - tc * dv, sc * dv + tc * du, du, dv, s1 - s0, t1 - t0};
    }
  }
  // prefer the longer side as the width
  if (best.h > best.w) {
    std::swap(best.w, best.h);
    const double du = best.du;
    best.du = -best.dv;
    best.dv = du;
  }
  return best;
}

// The face of `shape` nearest to p, with its distance.
std::pair<TopoDS_Face, double> nearestFace(const TopoDS_Shape& shape, const gp_Pnt& p, double tol) {
  TopoDS_Face best;
  double bestD = 1e300;
  const TopoDS_Vertex v = BRepBuilderAPI_MakeVertex(p);
  for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
    const TopoDS_Face& f = TopoDS::Face(ex.Current());
    Bnd_Box b;
    BRepBndLib::Add(f, b);
    b.Enlarge(tol);
    if (b.IsOut(p)) continue;
    BRepExtrema_DistShapeShape d(v, f);
    if (!d.IsDone() || d.NbSolution() == 0) continue;
    if (d.Value() < bestD) {
      bestD = d.Value();
      best = f;
    }
  }
  return {best, bestD};
}

// The picked face and a section of the bodies just inside it: the plane minus the bodies.
// Pieces of the section that do not reach the edge of its (large) rectangle are holes.
struct Section {
  TopoDS_Face face;       // the face picked
  gp_Pln pln;             // the section's plane, `depth` inside the face
  gp_Pnt origin;          // the picked point moved onto that plane
  gp_Dir n;               // the face's outward normal
  double depth = 0, L = 0, tol = 0;
  std::vector<TopoDS_Face> holes;
};

Section sectionAt(const Model& model, const std::vector<int>& bodiesIn, const Vec3& point, const Settings& s, int body) {
  std::vector<int> bodies = bodiesIn;
  if (bodies.empty())
    for (const auto& b : model.bodies())
      if (b.closed) bodies.push_back(b.index);
  if (bodies.empty()) throw std::runtime_error("no bodies");

  BBox env;
  for (int i : bodies) env.add(model.bodies()[i].bbox);
  const double diag = env.diagonal();
  Section sec;
  sec.tol = std::max(1e-4, 1e-4 * diag);
  const gp_Pnt P = geom::pnt(point);

  // 1. the picked face (on the given body, else on any body)
  double dist = 1e300;
  for (int i : bodies) {
    if (body >= 0 && i != body) continue;
    auto [f, d] = nearestFace(model.bodies()[i].shape, P, 10 * sec.tol);
    if (!f.IsNull() && d < dist) {
      sec.face = f;
      dist = d;
    }
  }
  if (sec.face.IsNull() || dist > 1e-2 * diag) throw std::runtime_error("the point is not on a body");
  BRepAdaptor_Surface surf(sec.face);
  if (surf.GetType() != GeomAbs_Plane)
    throw std::runtime_error("pick a flat face around the opening (its rim), not a curved one");

  // outward normal at the point
  double u, v;
  ElSLib::Parameters(surf.Plane(), P, u, v);
  BRepGProp_Face gf(sec.face);
  gp_Pnt onFace;
  gp_Vec nv;
  gf.Normal(u, v, onFace, nv);
  if (nv.Magnitude() < 1e-12) throw std::runtime_error("degenerate face");
  sec.n = gp_Dir(nv);

  // 2. the section just inside the face
  sec.depth = std::max(s.plug_depth, 2 * sec.tol);
  sec.origin = ElSLib::Value(u, v, surf.Plane()).Translated(gp_Vec(sec.n) * -sec.depth);
  sec.pln = gp_Pln(sec.origin, sec.n);
  sec.L = diag + gp_Vec(sec.origin, geom::pnt(env.min)).Magnitude() + gp_Vec(sec.origin, geom::pnt(env.max)).Magnitude();
  const TopoDS_Face rect = BRepBuilderAPI_MakeFace(sec.pln, -sec.L, sec.L, -sec.L, sec.L);

  TopTools_ListOfShape args, tools;
  args.Append(rect);
  for (int i : bodies) tools.Append(model.bodies()[i].shape);
  BRepAlgoAPI_Cut cut;
  cut.SetArguments(args);
  cut.SetTools(tools);
  cut.SetRunParallel(s.parallel);
  cut.Build();
  if (!cut.IsDone()) throw std::runtime_error("section of the bodies failed");

  for (TopExp_Explorer ex(cut.Shape(), TopAbs_FACE); ex.More(); ex.Next()) {
    const TopoDS_Face& f = TopoDS::Face(ex.Current());
    bool open = false;
    for (TopExp_Explorer ve(f, TopAbs_VERTEX); ve.More() && !open; ve.Next()) {
      double a, b;
      ElSLib::Parameters(sec.pln, BRep_Tool::Pnt(TopoDS::Vertex(ve.Current())), a, b);
      open = std::abs(a) > sec.L - 1e-6 * sec.L || std::abs(b) > sec.L - 1e-6 * sec.L;
    }
    if (!open) sec.holes.push_back(f);  // not the outside of the part
  }
  return sec;
}

// 3. a plug for a hole of the section, from its outline in plane coordinates
Plug plugForHole(const TopoDS_Face& hole, const Section& sec, const Settings& s) {
  std::vector<P2> pts;
  bool round = true;
  gp_Pnt centre;
  double radius = -1;
  const TopoDS_Wire outer = BRepTools::OuterWire(hole);
  for (TopExp_Explorer ex(outer, TopAbs_EDGE); ex.More(); ex.Next()) {
    BRepAdaptor_Curve c(TopoDS::Edge(ex.Current()));
    if (c.GetType() == GeomAbs_Circle) {
      const gp_Circ ci = c.Circle();
      if (radius < 0) {
        centre = ci.Location();
        radius = ci.Radius();
      } else if (std::abs(ci.Radius() - radius) > sec.tol || ci.Location().Distance(centre) > sec.tol) {
        round = false;
      }
    } else {
      round = false;
    }
    const double a = c.FirstParameter(), b = c.LastParameter();
    for (int q = 0; q <= 32; ++q) {
      double pu, pv2;
      ElSLib::Parameters(sec.pln, c.Value(a + (b - a) * q / 32.0), pu, pv2);
      pts.push_back({pu, pv2});
    }
  }
  if (pts.size() < 3) throw std::runtime_error("the opening's outline could not be read");

  Plug plug;
  plug.axis = geom::vec(sec.n);
  plug.length = sec.depth + s.plug_extension;
  if (round && radius > 0) {
    double cu, cv;
    ElSLib::Parameters(sec.pln, centre, cu, cv);
    plug.base = geom::vec(ElSLib::Value(cu, cv, sec.pln));
    plug.radius = radius + s.plug_margin;
    return plug;
  }
  const Rect r = minAreaRect(convexHull(pts));
  const gp_Ax3& ax = sec.pln.Position();
  const gp_Vec X(ax.XDirection()), Y(ax.YDirection());
  plug.shape = PlugShape::Box;
  plug.base = geom::vec(ElSLib::Value(r.cu, r.cv, sec.pln));
  plug.xdir = geom::vec(gp_Dir(X * r.du + Y * r.dv));
  plug.width = r.w + 2 * s.plug_margin;
  plug.height = r.h + 2 * s.plug_margin;
  plug.radius = plug.reach();
  return plug;
}

}  // namespace

Plug plugAtPoint(const Model& model, const std::vector<int>& bodies, const Vec3& point, const Settings& s, int body) {
  const Section sec = sectionAt(model, bodies, point, s, body);
  const TopoDS_Vertex pv = BRepBuilderAPI_MakeVertex(sec.origin);
  TopoDS_Face hole;
  double holeD = 1e300;
  for (const TopoDS_Face& f : sec.holes) {
    BRepExtrema_DistShapeShape d(pv, f);
    if (!d.IsDone() || d.NbSolution() == 0) continue;
    if (d.Value() < holeD) {
      holeD = d.Value();
      hole = f;
    }
  }
  if (hole.IsNull())
    throw std::runtime_error("no opening found in this face: it may leak to the outside through a gap, or pick the face around the opening's mouth");
  return plugForHole(hole, sec, s);
}

std::vector<Plug> plugsOnFace(const Model& model, const std::vector<int>& bodies, const Vec3& point, const Settings& s,
                              int body) {
  const Section sec = sectionAt(model, bodies, point, s, body);
  // The picked face without its holes: an opening of this face lies inside its outline
  BRepAdaptor_Surface surf(sec.face);
  const TopoDS_Face outline = BRepBuilderAPI_MakeFace(surf.Plane(), BRepTools::OuterWire(sec.face), true);
  std::vector<Plug> plugs;
  for (const TopoDS_Face& hole : sec.holes) {
    GProp_GProps props;
    BRepGProp::SurfaceProperties(hole, props);
    if (props.Mass() <= 0) continue;
    // the hole's centre, back on the face's plane
    const gp_Pnt centre = props.CentreOfMass().Translated(gp_Vec(sec.n) * sec.depth);
    BRepClass_FaceClassifier inside(outline, centre, sec.tol);
    if (inside.State() != TopAbs_IN && inside.State() != TopAbs_ON) continue;
    plugs.push_back(plugForHole(hole, sec, s));
  }
  if (plugs.empty())
    throw std::runtime_error("no openings found in this face: it may leak to the outside through a gap, or pick the flat face the openings are cut in");
  // in a stable order: along the face's first direction, then its second
  const gp_Ax3& ax = sec.pln.Position();
  const gp_Vec X(ax.XDirection()), Y(ax.YDirection());
  std::sort(plugs.begin(), plugs.end(), [&](const Plug& a, const Plug& b) {
    const gp_Vec pa(geom::pnt(a.base).XYZ()), pb(geom::pnt(b.base).XYZ());
    const double ax1 = pa.Dot(X), bx1 = pb.Dot(X);
    if (std::abs(ax1 - bx1) > sec.tol) return ax1 < bx1;
    return pa.Dot(Y) < pb.Dot(Y);
  });
  return plugs;
}

}  // namespace fluidx
