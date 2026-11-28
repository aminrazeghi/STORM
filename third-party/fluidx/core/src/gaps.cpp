#include "gaps.hpp"

#include <map>
#include <optional>

#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepOffset_MakeSimpleOffset.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <ShapeAnalysis_Surface.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>

#include "geom.hpp"

namespace fluidx {
namespace {

// Outward normal of `f` (a face of a solid) at the point of the face closest to `p`.
std::optional<gp_Dir> normalAt(const TopoDS_Face& f, const gp_Pnt& p) {
  Handle(Geom_Surface) s = BRep_Tool::Surface(f);
  if (s.IsNull()) return std::nullopt;
  ShapeAnalysis_Surface sas(s);
  const gp_Pnt2d uv = sas.ValueOfUV(p, 1e-6);
  BRepGProp_Face gf(f);
  gp_Pnt q;
  gp_Vec n;
  gf.Normal(uv.X(), uv.Y(), q, n);
  if (n.Magnitude() < 1e-12) return std::nullopt;
  return gp_Dir(n);
}

// A slab between face f and its copy moved by h along the outward normal.
std::optional<TopoDS_Shape> slab(const TopoDS_Face& f, double h) {
  GProp_GProps fp;
  BRepGProp::SurfaceProperties(f, fp);
  const gp_Pnt fc = fp.CentreOfMass();
  const auto n = normalAt(f, fc);
  if (!n) return std::nullopt;
  for (double sgn : {1.0, -1.0}) {
    try {
      BRepOffset_MakeSimpleOffset mk(f, sgn * h);
      mk.SetBuildSolidFlag(Standard_True);
      mk.Perform();
      if (!mk.IsDone()) continue;
      TopoDS_Shape s = mk.GetResultShape();
      TopExp_Explorer ex(s, TopAbs_SOLID);
      if (!ex.More()) continue;
      TopoDS_Shape solid = ex.Current();
      if (geom::volume(solid) < 0) solid.Reverse();
      // the offset sign convention depends on face orientation: keep the slab on the outward side
      const gp_Pnt sc = geom::centerOfMass(solid);
      if (gp_Vec(fc, sc).Dot(gp_Vec(*n)) > 0) return solid;
    } catch (const Standard_Failure&) {
    }
  }
  return std::nullopt;
}

struct FaceInfo {
  TopoDS_Face face;
  Bnd_Box box;
};

std::vector<FaceInfo> facesOf(const TopoDS_Shape& s, double enlarge) {
  std::vector<FaceInfo> out;
  TopTools_IndexedMapOfShape m;
  TopExp::MapShapes(s, TopAbs_FACE, m);
  for (int i = 1; i <= m.Extent(); ++i) {
    FaceInfo fi{TopoDS::Face(m(i)), {}};
    BRepBndLib::Add(fi.face, fi.box);
    fi.box.Enlarge(enlarge);
    out.push_back(fi);
  }
  return out;
}

}  // namespace

GapFill fillGaps(const std::vector<TopoDS_Shape>& bodies, double gap, const Progress* progress) {
  GapFill out;
  const double h = gap * 1.02;
  std::vector<Bnd_Box> boxes(bodies.size());
  for (size_t i = 0; i < bodies.size(); ++i) {
    BRepBndLib::Add(bodies[i], boxes[i]);
    boxes[i].Enlarge(gap);
  }
  std::vector<std::pair<size_t, size_t>> pairs;
  for (size_t i = 0; i < bodies.size(); ++i)
    for (size_t j = i + 1; j < bodies.size(); ++j)
      if (!boxes[i].IsOut(boxes[j])) pairs.emplace_back(i, j);

  std::map<size_t, std::vector<FaceInfo>> faceCache;
  auto faces = [&](size_t i) -> const std::vector<FaceInfo>& {
    auto it = faceCache.find(i);
    if (it == faceCache.end()) it = faceCache.emplace(i, facesOf(bodies[i], 0.5 * gap)).first;
    return it->second;
  };

  int failed = 0, invalid = 0;
  for (size_t k = 0; k < pairs.size(); ++k) {
    if (progress) {
      progress->check();
      progress->report(double(k) / pairs.size(), "closing gaps");
    }
    const auto [i, j] = pairs[k];
    {
      BRepExtrema_DistShapeShape d(bodies[i], bodies[j]);
      if (!d.IsDone() || d.Value() > gap) continue;
    }
    for (const FaceInfo& fa : faces(i)) {
      if (fa.box.IsOut(boxes[j])) continue;
      for (const FaceInfo& fb : faces(j)) {
        if (fa.box.IsOut(fb.box)) continue;
        BRepExtrema_DistShapeShape d(fa.face, fb.face);
        if (!d.IsDone() || d.NbSolution() == 0 || d.Value() > gap) continue;
        const gp_Pnt pa = d.PointOnShape1(1), pb = d.PointOnShape2(1);
        const auto na = normalAt(fa.face, pa);
        const auto nb = normalAt(fb.face, pb);
        // only faces that face each other: their outward normals are opposite
        if (!na || !nb || na->Dot(*nb) > -0.7) continue;
        const auto sa = slab(fa.face, h);
        const auto sb = slab(fb.face, h);
        if (!sa || !sb) {
          ++failed;
          continue;
        }
        BRepAlgoAPI_Common c(*sa, *sb);
        if (!c.IsDone() || c.Shape().IsNull()) continue;
        for (TopExp_Explorer ex(c.Shape(), TopAbs_SOLID); ex.More(); ex.Next())
          if (geom::volume(ex.Current()) > 1e-9) {
            if (geom::isValid(ex.Current())) out.fillers.push_back(ex.Current());
            else ++invalid;
          }
      }
    }
  }
  if (invalid) out.warnings.push_back("close_gaps: skipped " + std::to_string(invalid) + " invalid gap filler(s)");
  if (failed) out.warnings.push_back("close_gaps: could not build " + std::to_string(failed) + " gap filler(s)");
  return out;
}

}  // namespace fluidx
