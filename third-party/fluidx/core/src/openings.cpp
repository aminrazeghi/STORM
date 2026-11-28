#include "fluidx/openings.hpp"

#include <algorithm>
#include <cmath>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepTools.hxx>
#include <gp_Ax2.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <ElCLib.hxx>
#include <gp.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Lin.hxx>

#include "fluidx/progress.hpp"
#include "geom.hpp"

namespace fluidx {
namespace {

struct Bore {
  int body = -1;
  gp_Ax1 axis;  // location on the axis, direction arbitrary but fixed
  double radius = 0;
  std::vector<int> faces;
  std::vector<TopoDS_Face> shapes;
  double coverage = 0;  // radians covered by the faces
  std::vector<double> ts;  // axial positions of boundary samples
};

// An opening candidate with its axial extent, used for de-duplication.
struct Candidate {
  Opening o;
  double t_inner = 0, t_outer = 0;  // along o.axis, measured from the bore axis location
  gp_Ax1 line;
  std::vector<gp_Pnt> escapes;  // ray starts that left the assembly
  int free_starts = 0;          // ray starts not inside a body
};

bool sameCylinder(const Bore& b, const gp_Ax1& ax, double r) {
  const double tol = 1e-4 * std::max(1.0, r);
  if (std::abs(b.radius - r) > tol) return false;
  if (!b.axis.Direction().IsParallel(ax.Direction(), 1e-6)) return false;
  return gp_Lin(b.axis).Distance(ax.Location()) < tol;
}

// true when the cylinder face is the wall of a hole (material outside the cylinder).
bool isHole(const TopoDS_Face& f, const gp_Cylinder& cyl) {
  double u0, u1, v0, v1;
  BRepTools::UVBounds(f, u0, u1, v0, v1);
  BRepGProp_Face gf(f);
  gp_Pnt p;
  gp_Vec n;
  gf.Normal(0.5 * (u0 + u1), 0.5 * (v0 + v1), p, n);
  const gp_Lin axis(cyl.Axis());
  const gp_Pnt foot = ElCLib::Value(ElCLib::Parameter(axis, p), axis);
  const gp_Vec radial(foot, p);
  return n.Dot(radial) < 0;
}

double axial(const gp_Ax1& ax, const gp_Pnt& p) {
  return gp_Vec(ax.Location(), p).Dot(gp_Vec(ax.Direction()));
}

}  // namespace

void makePlug(Opening& o, double span, const Settings& s) {
  const gp_Pnt end = geom::pnt(o.end_center);
  const gp_Vec ax(geom::dir(o.axis));
  const gp_Pnt base = end.Translated(-ax * (span + s.plug_depth));
  o.plug.base = geom::vec(base);
  o.plug.axis = o.axis;
  o.plug.radius = o.radius + s.plug_margin;
  o.plug.length = span + s.plug_depth + s.plug_extension;
  o.inlet_plane.point = o.plug.base;
  o.inlet_plane.normal = geom::vec(gp_Dir(-ax));
}

std::array<Vec3, 2> plugCrossAxes(const Plug& plug) {
  const gp_Ax2 f = geom::plugFrame(plug);
  return {geom::vec(f.XDirection()), geom::vec(f.YDirection())};
}

Opening openingFromPlug(const Plug& plug, int id) {
  Opening o;
  o.id = id;
  o.end_center = plug.base;
  o.axis = plug.axis;
  o.kind = plug.isBox() ? "user-box" : "user";
  o.radius = plug.reach();
  o.plug = plug;
  o.inlet_plane.point = plug.base;
  o.inlet_plane.normal = geom::vec(gp_Dir(-gp_Vec(geom::dir(plug.axis))));
  return o;
}

std::vector<Opening> detectOpenings(const Model& model, const std::vector<int>& bodiesIn,
                                    const Settings& s, const Progress* progress) {
  std::vector<int> bodies = bodiesIn;
  if (bodies.empty())
    for (const auto& b : model.bodies())
      if (b.closed) bodies.push_back(b.index);

  BBox env;
  std::vector<TopoDS_Shape> shapes;
  for (int i : bodies) {
    shapes.push_back(model.bodies()[i].shape);
    env.add(model.bodies()[i].bbox);
  }
  const double rayLen = 2.0 * env.diagonal() + 1.0;
  geom::RayCaster caster(shapes);

  std::vector<Candidate> cands;
  for (size_t bi = 0; bi < bodies.size(); ++bi) {
    if (progress) {
      progress->check();
      progress->report(double(bi) / bodies.size(), "finding openings");
    }
    const Body& body = model.bodies()[bodies[bi]];

    // 1. group hole-type cylinder faces into bores
    std::vector<Bore> bores;
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(body.shape, TopAbs_FACE, faces);
    for (int fi = 1; fi <= faces.Extent(); ++fi) {
      const TopoDS_Face& f = TopoDS::Face(faces(fi));
      BRepAdaptor_Surface surf(f, Standard_False);
      if (surf.GetType() != GeomAbs_Cylinder) continue;
      const gp_Cylinder cyl = surf.Cylinder();
      const double r = cyl.Radius();
      if (r < s.min_radius || (s.max_radius > 0 && r > s.max_radius)) continue;
      if (!isHole(f, cyl)) continue;
      double u0, u1, v0, v1;
      BRepTools::UVBounds(f, u0, u1, v0, v1);
      auto it = std::find_if(bores.begin(), bores.end(),
                             [&](const Bore& b) { return sameCylinder(b, cyl.Axis(), r); });
      if (it == bores.end()) {
        bores.push_back({body.index, cyl.Axis(), r, {}, {}, 0, {}});
        it = bores.end() - 1;
      }
      it->faces.push_back(fi - 1);
      it->shapes.push_back(f);
      it->coverage += std::min(u1 - u0, 2 * M_PI);
    }

    // 1b. split each cylinder into connected axial pieces: two flanges on one
    //      axis are two bores, not one.
    std::vector<Bore> pieces;
    for (const Bore& cyl : bores) {
      struct FaceSpan {
        int index;
        TopoDS_Face face;
        double coverage, t0, t1;
        std::vector<double> ts;
      };
      std::vector<FaceSpan> spans;
      for (size_t k = 0; k < cyl.shapes.size(); ++k) {
        FaceSpan fs{cyl.faces[k], cyl.shapes[k], 0, 0, 0, {}};
        double u0, u1, v0, v1;
        BRepTools::UVBounds(fs.face, u0, u1, v0, v1);
        fs.coverage = std::min(u1 - u0, 2 * M_PI);
        for (TopExp_Explorer ex(fs.face, TopAbs_EDGE); ex.More(); ex.Next()) {
          BRepAdaptor_Curve c(TopoDS::Edge(ex.Current()));
          if (c.GetType() == GeomAbs_Line && c.Line().Direction().IsParallel(cyl.axis.Direction(), 1e-6))
            continue;  // seam / split line along the axis
          const double a = c.FirstParameter(), b = c.LastParameter();
          for (int q = 0; q <= 16; ++q) fs.ts.push_back(axial(cyl.axis, c.Value(a + (b - a) * q / 16.0)));
        }
        if (fs.ts.empty()) continue;
        const auto [mn, mx] = std::minmax_element(fs.ts.begin(), fs.ts.end());
        fs.t0 = *mn;
        fs.t1 = *mx;
        spans.push_back(std::move(fs));
      }
      std::sort(spans.begin(), spans.end(), [](const FaceSpan& a, const FaceSpan& b) { return a.t0 < b.t0; });
      const double tol = 1e-4 * std::max(1.0, cyl.radius);
      for (size_t k = 0; k < spans.size();) {
        Bore piece{cyl.body, cyl.axis, cyl.radius, {}, {}, 0, {}};
        std::vector<double> ts;
        double end = spans[k].t1;
        // faces whose spans overlap form one piece; coverage is summed per piece
        for (; k < spans.size() && spans[k].t0 <= end + tol; ++k) {
          end = std::max(end, spans[k].t1);
          piece.faces.push_back(spans[k].index);
          piece.shapes.push_back(spans[k].face);
          piece.coverage += spans[k].coverage;
          ts.insert(ts.end(), spans[k].ts.begin(), spans[k].ts.end());
        }
        piece.ts = std::move(ts);
        pieces.push_back(std::move(piece));
      }
    }

    // 2. each bore end that sees the outside is an opening
    for (const Bore& bore : pieces) {
      if (bore.coverage < 0.75 * 2 * M_PI) continue;  // a fillet or a partial wall
      const std::vector<double>& ts = bore.ts;
      if (ts.size() < 2) continue;
      const auto [mn, mx] = std::minmax_element(ts.begin(), ts.end());
      const double T0 = *mn, T1 = *mx, mid = 0.5 * (T0 + T1);
      if (T1 - T0 < 1e-6) continue;
      double loPlus = T1, hiMinus = T0;
      for (double t : ts) {
        if (t > mid) loPlus = std::min(loPlus, t);
        else hiMinus = std::max(hiMinus, t);
      }

      const gp_Dir D = bore.axis.Direction();
      const gp_Pnt O = bore.axis.Location();
      int openEnds[2] = {-1, -1};  // candidate index of the + and - end
      for (int sign : {+1, -1}) {
        const double tOuter = sign > 0 ? T1 : T0;
        const double tInner = sign > 0 ? loPlus : hiMinus;
        const gp_Dir out = sign > 0 ? D : D.Reversed();
        const double eps = std::min(0.05 * (T1 - T0), std::max(1e-3, 0.01 * bore.radius));
        const gp_Pnt c0 = O.Translated(gp_Vec(D) * (tInner - sign * eps));

        // rays: center + two rings
        gp_Dir ux = (std::abs(out.X()) < 0.9) ? gp_Dir(out.Crossed(gp::DX())) : gp_Dir(out.Crossed(gp::DY()));
        gp_Dir uy = out.Crossed(ux);
        // start points on rings across the bore; points inside a body (a pin or
        // a bolt sitting in the bore) are not part of the opening and are skipped
        std::vector<gp_Pnt> starts{c0};
        const int n = std::max(3, s.samples);
        int ring = 0;
        for (double fr : {0.95, 0.75, 0.5, 0.25}) {
          for (int k = 0; k < n; ++k) {
            const double a = 2 * M_PI * (k + 0.5 * (ring % 2)) / n;
            starts.push_back(c0.Translated(gp_Vec(ux) * (fr * bore.radius * std::cos(a)) +
                                           gp_Vec(uy) * (fr * bore.radius * std::sin(a))));
          }
          ++ring;
        }
        // A blocked ray may have started inside a body (a pin or bolt in the
        // bore); such starts are dropped. Stop early once the threshold is out of reach.
        int escaped = 0, blocked = 0;
        std::vector<gp_Pnt> escapes;
        const int count = static_cast<int>(starts.size());
        for (int q = 0; q < count; ++q) {
          const auto c = caster.cast(starts[q], out, rayLen);
          if (!c.hit) {
            ++escaped;
            escapes.push_back(starts[q]);
          }
          else if (!c.startInside) ++blocked;
          const int rest = count - q - 1;
          if (escaped + rest < s.ray_fraction * (escaped + blocked + rest)) break;
        }
        const int total = escaped + blocked;
        if (total < 3) continue;
        const int needed = static_cast<int>(std::ceil(s.ray_fraction * total - 1e-9));
        if (escaped < needed) continue;
        const double frac = double(escaped) / total;
        openEnds[sign > 0 ? 0 : 1] = static_cast<int>(cands.size());

        Candidate c;
        c.o.body = body.name;
        c.o.body_index = body.index;
        c.o.faces = bore.faces;
        c.o.kind = "cylinder";
        c.o.end_center = geom::vec(O.Translated(gp_Vec(D) * tOuter));
        c.o.axis = geom::vec(out);
        c.o.radius = bore.radius;
        c.o.bore_length = T1 - T0;
        c.o.ray_escape_fraction = frac;
        makePlug(c.o, std::abs(tOuter - tInner), s);
        c.line = gp_Ax1(O, out);
        c.t_outer = sign * tOuter;  // measured along `out`
        c.t_inner = sign * (sign > 0 ? T0 : T1);
        c.escapes = std::move(escapes);
        c.free_starts = total;
        cands.push_back(std::move(c));
      }
      if (openEnds[0] >= 0 && openEnds[1] >= 0)
        cands[openEnds[0]].o.through = cands[openEnds[1]].o.through = true;
    }
  }

  // 3. drop an opening whose end sits inside a wider coaxial opening's bore
  //    (a bore that ends in a counterbore), and exact duplicates.
  std::vector<bool> drop(cands.size(), false);
  for (size_t i = 0; i < cands.size(); ++i) {
    for (size_t j = 0; j < cands.size(); ++j) {
      if (i == j || drop[j]) continue;
      const Candidate& a = cands[i];
      const Candidate& b = cands[j];
      if (!a.line.Direction().IsEqual(b.line.Direction(), 1e-4)) continue;
      const double tol = 1e-3 * std::max(1.0, b.o.radius);
      if (gp_Lin(b.line).Distance(geom::pnt(a.o.end_center)) > tol) continue;
      const double ta = axial(gp_Ax1(b.line.Location(), b.line.Direction()), geom::pnt(a.o.end_center));
      const bool insideB = ta >= std::min(b.t_inner, b.t_outer) - tol && ta <= b.t_outer + tol;
      if (b.o.radius > a.o.radius + tol && insideB) { drop[i] = true; break; }
      if (std::abs(b.o.radius - a.o.radius) <= tol && std::abs(ta - b.t_outer) <= tol && j < i) {
        drop[i] = true;
        break;
      }
    }
  }

  // 4. an end that only sees the outside through another opening (a deep bore
  //    whose line of sight runs out through a different port) is not an opening:
  //    re-cast its escaping rays with the other candidates' plugs in place.
  {
    std::vector<TopoDS_Shape> plugs(cands.size());
    for (size_t i = 0; i < cands.size(); ++i)
      if (!drop[i])
        plugs[i] = geom::plugSolid(cands[i].o.plug);
    std::vector<bool> shadowed(cands.size(), false);
    for (size_t i = 0; i < cands.size(); ++i) {
      if (drop[i]) continue;
      if (progress) progress->check();
      std::vector<TopoDS_Shape> others;
      for (size_t j = 0; j < cands.size(); ++j)
        if (j != i && !drop[j]) others.push_back(plugs[j]);
      if (others.empty()) continue;
      geom::RayCaster plugCaster(others);
      const gp_Dir out = geom::dir(cands[i].o.axis);
      int still = 0;
      for (const gp_Pnt& p : cands[i].escapes)
        if (!plugCaster.hits(p, out, rayLen)) ++still;
      const double frac = double(still) / std::max(1, cands[i].free_starts);
      if (frac < s.ray_fraction) shadowed[i] = true;
      else cands[i].o.ray_escape_fraction = frac;
    }
    for (size_t i = 0; i < cands.size(); ++i)
      if (shadowed[i]) drop[i] = true;
  }

  std::vector<Opening> out;
  for (size_t i = 0; i < cands.size(); ++i)
    if (!drop[i]) out.push_back(cands[i].o);
  std::stable_sort(out.begin(), out.end(), [](const Opening& a, const Opening& b) {
    if (std::abs(a.radius - b.radius) > 1e-6) return a.radius > b.radius;
    for (int k = 0; k < 3; ++k)
      if (std::abs(a.end_center[k] - b.end_center[k]) > 1e-6) return a.end_center[k] > b.end_center[k];
    return false;
  });
  for (size_t i = 0; i < out.size(); ++i) out[i].id = static_cast<int>(i);
  if (progress) progress->report(1.0, "finding openings");
  return out;
}

}  // namespace fluidx
