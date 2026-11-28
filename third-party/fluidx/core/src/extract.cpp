#include "fluidx/extract.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>

#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <BRepGProp.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Ax2.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>

#include "fluidx/model.hpp"
#include "fluidx/openings.hpp"
#include "fluidx/progress.hpp"
#include "geom.hpp"
#include "gaps.hpp"

namespace fluidx {
namespace {

bool excluded(const std::string& name, const Job& job) {
  for (const auto& e : job.exclude_bodies) {
    if (job.exclude_match == ExcludeMatch::Exact ? name == e : name.find(e) != std::string::npos)
      return true;
  }
  return false;
}

// "A\nA\nB\n" -> "A x2, B"
std::string summarizeAlerts(const std::string& dump) {
  std::vector<std::pair<std::string, int>> counts;
  std::istringstream in(dump);
  std::string line;
  while (std::getline(in, line)) {
    while (!line.empty() && (line.back() == ' ' || line.back() == '\r')) line.pop_back();
    if (line.empty()) continue;
    auto it = std::find_if(counts.begin(), counts.end(), [&](const auto& c) { return c.first == line; });
    if (it == counts.end()) counts.emplace_back(line, 1);
    else ++it->second;
  }
  std::string out;
  for (const auto& [name, n] : counts) {
    if (!out.empty()) out += ", ";
    out += name.rfind("BOPAlgo_Alert", 0) == 0 ? name.substr(13) : name;
    if (n > 1) out += " x" + std::to_string(n);
  }
  return out;
}

std::string bopErrors(const BRepAlgoAPI_BooleanOperation& op) {
  std::ostringstream ss;
  op.DumpErrors(ss);
  return summarizeAlerts(ss.str());
}

// Port faces of `solid` for opening `o`: planar faces on the inlet plane within the plug radius.
PortFace findPort(const TopoDS_Shape& solid, const Opening& o) {
  PortFace pf;
  pf.opening = o.id;
  const gp_Pnt p0 = geom::pnt(o.inlet_plane.point);
  const gp_Dir ax = geom::dir(o.plug.axis);
  const double tol = 1e-4 * std::max(1.0, o.plug.reach());
  TopTools_IndexedMapOfShape faces;
  TopExp::MapShapes(solid, TopAbs_FACE, faces);
  BRep_Builder bb;
  TopoDS_Compound comp;
  bb.MakeCompound(comp);
  gp_XYZ weighted(0, 0, 0);
  for (int i = 1; i <= faces.Extent(); ++i) {
    const TopoDS_Face& f = TopoDS::Face(faces(i));
    BRepAdaptor_Surface s(f, Standard_False);
    if (s.GetType() != GeomAbs_Plane) continue;
    const gp_Pln pl = s.Plane();
    if (!pl.Axis().Direction().IsParallel(ax, 1e-6)) continue;
    if (pl.Distance(p0) > tol) continue;
    GProp_GProps g;
    BRepGProp::SurfaceProperties(f, g);
    if (!geom::plugCovers(o.plug, g.CentreOfMass())) continue;
    pf.faces.push_back(i - 1);
    pf.area += g.Mass();
    weighted += g.CentreOfMass().XYZ() * g.Mass();
    bb.Add(comp, f);
  }
  if (!pf.faces.empty()) {
    pf.centroid = geom::vec(weighted / pf.area);
    pf.outward_normal = o.plug.axis;
    pf.shape = comp;
  }
  return pf;
}

bool nearlyEqualBox(const BBox& a, const BBox& b, double tol) {
  for (int i = 0; i < 3; ++i)
    if (std::abs(a.min[i] - b.min[i]) > tol || std::abs(a.max[i] - b.max[i]) > tol) return false;
  return true;
}

}  // namespace

std::vector<int> selectBodies(const Model& model, const Job& job, std::vector<std::string>* warnings) {
  std::vector<int> out;
  std::vector<std::string> open;
  for (const auto& b : model.bodies()) {
    if (excluded(b.name, job)) continue;
    if (!b.closed) {
      open.push_back(b.name);
      continue;
    }
    out.push_back(b.index);
  }
  if (warnings && !open.empty()) {
    std::string w = "open (non-solid) bodies were left out:";
    for (size_t i = 0; i < open.size(); ++i) w += (i ? ", " : " ") + open[i];
    warnings->push_back(w);
  }
  return out;
}

std::vector<Opening> jobOpenings(const Model& model, const Job& job, const Progress* progress) {
  std::vector<Opening> out;
  int next = 0;
  if (job.auto_openings) {
    auto all = detectOpenings(model, selectBodies(model, job), job.settings, progress);
    next = static_cast<int>(all.size());
    for (auto& o : all)
      if (std::find(job.skip_openings.begin(), job.skip_openings.end(), o.id) == job.skip_openings.end())
        out.push_back(std::move(o));
  }
  for (const auto& p : job.extra_plugs) out.push_back(openingFromPlug(p, next++));
  return out;
}

Result extract(const Model& model, const Job& job, const std::vector<Opening>& openings,
               const Progress* progress) {
  const auto t0 = std::chrono::steady_clock::now();
  const Settings& s = job.settings;
  Result r;
  r.openings = openings;
  const std::vector<int> bodies = selectBodies(model, job, &r.warnings);
  if (bodies.empty()) throw Error("no closed bodies to work with");

  // envelope
  BBox env;
  for (int i : bodies) {
    env.add(model.bodies()[i].bbox);
    r.bodies_used.push_back(model.bodies()[i].name);
  }
  for (const auto& o : openings) env.add(geom::plugBounds(o.plug));
  for (int k = 0; k < 3; ++k) {
    env.min[k] -= s.envelope_margin;
    env.max[k] += s.envelope_margin;
  }
  r.envelope = env;

  // tools
  TopTools_ListOfShape args, tools;
  args.Append(BRepPrimAPI_MakeBox(geom::pnt(env.min), geom::pnt(env.max)).Solid());
  std::vector<TopoDS_Shape> bodyShapes;
  for (int i : bodies) bodyShapes.push_back(model.bodies()[i].shape);
  if (s.close_gaps > 0) {
    if (progress) progress->report(0.0, "closing gaps");
    GapFill fill = fillGaps(bodyShapes, s.close_gaps, progress);
    for (const auto& w : fill.warnings) r.warnings.push_back(w);
    for (const auto& f : fill.fillers) tools.Append(f);
    r.gap_fillers = fill.fillers;
  }
  for (const auto& b : bodyShapes) tools.Append(b);
  for (const auto& o : openings) tools.Append(geom::plugSolid(o.plug));

  // boolean
  if (progress) {
    progress->check();
    progress->report(0.0, "boolean");
  }
  BRepAlgoAPI_Cut op;
  op.SetArguments(args);
  op.SetTools(tools);
  op.SetRunParallel(s.parallel);
  op.SetNonDestructive(Standard_True);
  op.SetUseOBB(Standard_True);
  if (s.fuzzy > 0) op.SetFuzzyValue(s.fuzzy);
  Handle(geom::ProgressBridge) bridge = new geom::ProgressBridge(progress, 0.0, 1.0, "boolean");
  op.Build(bridge->Start());
  if (progress) progress->check();
  if (op.HasErrors() || !op.IsDone()) throw Error("boolean failed: " + bopErrors(op));
  if (op.HasWarnings()) {
    std::ostringstream ss;
    op.DumpWarnings(ss);
    const std::string w = summarizeAlerts(ss.str());
    if (!w.empty()) r.warnings.push_back("boolean warnings: " + w);
  }
  const TopoDS_Shape voidShape = op.Shape();

  // lumps
  if (progress) progress->report(0.0, "classifying regions");
  std::vector<TopoDS_Shape> lumps;
  for (TopExp_Explorer ex(voidShape, TopAbs_SOLID); ex.More(); ex.Next()) lumps.push_back(ex.Current());
  r.lumps = static_cast<int>(lumps.size());
  // The exterior is the lump that fills the envelope box and contains a point
  // just inside its corner (the margin keeps bodies and plugs away from it).
  // Booleans can leave the exterior unorientable, which defeats the classifier,
  // and other broken lumps may classify the corner as inside, so the box match
  // (tolerance-free) comes before the classifier alone.
  {
    const double m = 0.5 * std::max(1e-3, s.envelope_margin);
    const gp_Pnt corner(env.min[0] + m, env.min[1] + m, env.min[2] + m);
    const double boxTol = 1e-3 * env.diagonal();
    std::vector<bool> fills(lumps.size());
    for (size_t i = 0; i < lumps.size(); ++i) fills[i] = nearlyEqualBox(geom::bbox(lumps[i], true), env, boxTol);
    for (size_t i = 0; i < lumps.size() && r.exterior_lump < 0; ++i)
      if (fills[i] && geom::inside(lumps[i], corner)) r.exterior_lump = static_cast<int>(i);
    for (size_t i = 0; i < lumps.size() && r.exterior_lump < 0; ++i)
      if (fills[i]) r.exterior_lump = static_cast<int>(i);
    for (size_t i = 0; i < lumps.size() && r.exterior_lump < 0; ++i)
      if (geom::inside(lumps[i], corner)) r.exterior_lump = static_cast<int>(i);
  }

  // leaking openings: their port face belongs to the exterior
  if (r.exterior_lump >= 0) {
    for (const auto& o : openings)
      if (!findPort(lumps[r.exterior_lump], o).faces.empty()) r.leaking_openings.push_back(o.id);
  }

  std::vector<Region> regions;
  std::vector<PortFace> ports;
  for (size_t i = 0; i < lumps.size(); ++i) {
    if (progress) {
      progress->check();
      progress->report(double(i) / lumps.size(), "classifying regions");
    }
    if (static_cast<int>(i) == r.exterior_lump) continue;
    Region reg;
    reg.lump = static_cast<int>(i);
    reg.shape = lumps[i];
    reg.volume = geom::volume(lumps[i]);
    if (reg.volume < s.min_region_volume) {
      ++r.dropped_slivers;
      continue;
    }
    reg.area = geom::area(lumps[i]);
    reg.bbox = geom::bbox(lumps[i]);
    reg.center = geom::vec(geom::centerOfMass(lumps[i]));
    reg.valid = geom::isValid(lumps[i]) && reg.area > 0;
    std::vector<PortFace> mine;
    for (const auto& o : openings) {
      PortFace pf = findPort(lumps[i], o);
      if (pf.faces.empty()) continue;
      reg.ports.push_back(o.id);
      mine.push_back(std::move(pf));
    }
    if (reg.ports.empty() && reg.area <= 0) {
      r.dropped.push_back({reg.volume, reg.center, "degenerate geometry"});
      continue;
    }
    {
      // A region inside a body means the boolean did not subtract that body.
      if (auto ip = geom::interiorPoint(lumps[i])) {
        bool inBody = false;
        for (int bi : bodies) {
          const Body& b = model.bodies()[bi];
          if (geom::toBnd(b.bbox).IsOut(*ip)) continue;
          if (geom::inside(b.shape, *ip)) { inBody = true; break; }
        }
        if (inBody) {
          r.dropped.push_back({reg.volume, reg.center, "inside a body"});
          if (!reg.ports.empty())
            r.warnings.push_back("a region touching ports " + [&] {
              std::string t;
              for (size_t q = 0; q < reg.ports.size(); ++q) t += (q ? "," : "") + std::to_string(reg.ports[q]);
              return t;
            }() + " lies inside a body and was dropped (" + std::to_string(reg.volume) + " mm3)");
          continue;
        }
      }
    }
    for (auto& pf : mine) ports.push_back(std::move(pf));
    regions.push_back(std::move(reg));
  }

  // ids: largest first
  std::vector<size_t> order(regions.size());
  for (size_t i = 0; i < order.size(); ++i) order[i] = i;
  std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return regions[a].volume > regions[b].volume; });
  std::vector<int> idOfLump(lumps.size(), -1);
  for (size_t k = 0; k < order.size(); ++k) {
    Region reg = std::move(regions[order[k]]);
    reg.id = static_cast<int>(k);
    idOfLump[reg.lump] = reg.id;
    r.regions.push_back(std::move(reg));
  }
  // port faces need the region id; match by solid
  for (auto& pf : ports) {
    for (const auto& reg : r.regions) {
      if (std::find(reg.ports.begin(), reg.ports.end(), pf.opening) == reg.ports.end()) continue;
      TopExp_Explorer ex(pf.shape, TopAbs_FACE);
      TopTools_IndexedMapOfShape fm;
      TopExp::MapShapes(reg.shape, TopAbs_FACE, fm);
      if (ex.More() && fm.Contains(ex.Current())) { pf.region = reg.id; break; }
    }
  }
  std::sort(ports.begin(), ports.end(), [](const PortFace& a, const PortFace& b) {
    return a.region != b.region ? a.region < b.region : a.opening < b.opening;
  });
  r.port_faces = std::move(ports);

  {
    int n = 0, bad = 0;
    double v = 0;
    for (const auto& d : r.dropped) {
      if (d.reason == "inside a body") { ++n; v += d.volume; }
      else ++bad;
    }
    if (n) {
      std::ostringstream ss;
      ss << n << " region(s) were dropped because they lie inside a body "
         << "(a body the boolean failed to subtract): " << v << " mm3";
      r.warnings.push_back(ss.str());
    }
    if (bad) r.warnings.push_back(std::to_string(bad) + " degenerate region(s) without ports were dropped");
  }
  if (r.regions.empty()) r.warnings.push_back("no internal region found: the cavity is open to the outside somewhere");
  if (!r.leaking_openings.empty()) {
    std::string w = "openings whose inside is connected to the exterior (a leak through a gap between parts, "
                    "a missed opening, or a through-hole):";
    for (size_t i = 0; i < r.leaking_openings.size(); ++i)
      w += (i ? ", " : " ") + std::to_string(r.leaking_openings[i]);
    r.warnings.push_back(w);
  }

  keepRegions(r, job.keep, job.keep_regions);
  if (progress) progress->report(1.0, "done");
  r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  return r;
}

void keepRegions(Result& r, KeepMode mode, const std::vector<int>& ids) {
  r.kept.clear();
  switch (mode) {
    case KeepMode::Largest: {
      int best = -1;
      for (const auto& reg : r.regions)  // sorted largest first
        if (!reg.ports.empty()) { best = reg.id; break; }
      if (best < 0 && !r.regions.empty()) best = r.regions.front().id;
      if (best >= 0) r.kept.push_back(best);
      break;
    }
    case KeepMode::Ported:
      for (const auto& reg : r.regions)
        if (!reg.ports.empty()) r.kept.push_back(reg.id);
      break;
    case KeepMode::All:
      for (const auto& reg : r.regions) r.kept.push_back(reg.id);
      break;
    case KeepMode::Ids:
      for (int id : ids)
        if (id >= 0 && id < static_cast<int>(r.regions.size())) r.kept.push_back(id);
      break;
  }
  r.fluid_volume = 0;
  r.fluid.Nullify();
  if (r.kept.size() == 1) {
    r.fluid = r.regions[r.kept[0]].shape;
    r.fluid_volume = r.regions[r.kept[0]].volume;
  } else if (!r.kept.empty()) {
    BRep_Builder b;
    TopoDS_Compound c;
    b.MakeCompound(c);
    for (int id : r.kept) {
      b.Add(c, r.regions[id].shape);
      r.fluid_volume += r.regions[id].volume;
    }
    r.fluid = c;
  }
}

Result run(const Job& job, const Progress* progress) {
  Model m = Model::load(job.cad, progress);
  auto openings = jobOpenings(m, job, progress);
  return extract(m, job, openings, progress);
}

}  // namespace fluidx
