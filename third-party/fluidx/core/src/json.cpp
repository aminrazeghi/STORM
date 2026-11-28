#include <algorithm>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "fluidx/io.hpp"
#include "fluidx/progress.hpp"

namespace fluidx {
using json = nlohmann::ordered_json;

namespace {

json bboxJson(const BBox& b) { return {{"min", b.min}, {"max", b.max}}; }

json plugJson(const Plug& p) {
  json j = {{"base", p.base}, {"axis", p.axis}, {"radius", p.radius}, {"length", p.length}};
  if (p.isBox()) {
    j["shape"] = "box";
    j["xdir"] = p.xdir;
    j["width"] = p.width;
    j["height"] = p.height;
  }
  return j;
}

Plug plugFrom(const json& j) {
  Plug p;
  p.base = j.at("base").get<Vec3>();
  p.axis = j.value("axis", Vec3{0, 0, 1});
  p.length = j.at("length").get<double>();
  p.shape = plugShapeFromString(j.value("shape", std::string("cylinder")));
  if (p.isBox()) {
    p.xdir = j.value("xdir", Vec3{1, 0, 0});
    p.width = j.at("width").get<double>();
    p.height = j.at("height").get<double>();
  }
  p.radius = j.value("radius", p.reach());
  return p;
}

template <class T>
void opt(const json& j, const char* key, T& v) {
  if (j.contains(key) && !j[key].is_null()) v = j[key].get<T>();
}

json settingsJson(const Settings& s) {
  return {{"plug_depth", s.plug_depth},         {"plug_margin", s.plug_margin},
          {"plug_extension", s.plug_extension}, {"samples", s.samples},
          {"min_radius", s.min_radius},         {"max_radius", s.max_radius},
          {"ray_fraction", s.ray_fraction},     {"envelope_margin", s.envelope_margin},
          {"fuzzy", s.fuzzy},                   {"close_gaps", s.close_gaps},
          {"parallel", s.parallel},             {"min_region_volume", s.min_region_volume},
          {"stl", s.stl},                       {"stl_deflection", s.stl_deflection},
          {"stl_angle", s.stl_angle},           {"write_regions", s.write_regions},
          {"write_ports", s.write_ports}};
}

Settings settingsFrom(const json& j) {
  Settings s;
  opt(j, "plug_depth", s.plug_depth);
  opt(j, "plug_margin", s.plug_margin);
  opt(j, "plug_extension", s.plug_extension);
  opt(j, "samples", s.samples);
  opt(j, "min_radius", s.min_radius);
  opt(j, "max_radius", s.max_radius);
  opt(j, "ray_fraction", s.ray_fraction);
  opt(j, "envelope_margin", s.envelope_margin);
  opt(j, "fuzzy", s.fuzzy);
  opt(j, "close_gaps", s.close_gaps);
  opt(j, "parallel", s.parallel);
  opt(j, "min_region_volume", s.min_region_volume);
  opt(j, "stl", s.stl);
  opt(j, "stl_deflection", s.stl_deflection);
  opt(j, "stl_angle", s.stl_angle);
  opt(j, "write_regions", s.write_regions);
  opt(j, "write_ports", s.write_ports);
  return s;
}

json openingJson(const Opening& o) {
  return {{"id", o.id},
          {"body", o.body},
          {"faces", o.faces},
          {"kind", o.kind},
          {"end_center", o.end_center},
          {"axis", o.axis},
          {"radius", o.radius},
          {"bore_length", o.bore_length},
          {"ray_escape_fraction", o.ray_escape_fraction},
          {"through", o.through},
          {"plug", plugJson(o.plug)},
          {"inlet_plane", {{"point", o.inlet_plane.point}, {"normal", o.inlet_plane.normal}}}};
}

}  // namespace

Job jobFromJson(const std::string& text) {
  json j;
  try {
    j = json::parse(text);
  } catch (const std::exception& e) {
    throw Error(std::string("invalid job JSON: ") + e.what());
  }
  Job job;
  opt(j, "cad", job.cad);
  opt(j, "out_dir", job.out_dir);
  opt(j, "exclude_bodies", job.exclude_bodies);
  if (j.value("exclude_match", std::string("exact")) == "contains") job.exclude_match = ExcludeMatch::Contains;
  opt(j, "auto_openings", job.auto_openings);
  opt(j, "skip_openings", job.skip_openings);
  if (j.contains("extra_plugs"))
    for (const auto& p : j["extra_plugs"]) job.extra_plugs.push_back(plugFrom(p));
  if (j.contains("keep")) {
    if (j["keep"].is_array()) {
      job.keep = KeepMode::Ids;
      job.keep_regions = j["keep"].get<std::vector<int>>();
    } else {
      job.keep = keepModeFromString(j["keep"].get<std::string>());
    }
  }
  opt(j, "keep_regions", job.keep_regions);
  opt(j, "fluid_name", job.fluid_name);
  if (j.contains("settings")) job.settings = settingsFrom(j["settings"]);
  return job;
}

Job loadJob(const std::string& path) {
  std::ifstream f(path);
  if (!f) throw Error("cannot open " + path);
  std::stringstream ss;
  ss << f.rdbuf();
  return jobFromJson(ss.str());
}

std::string jobToJson(const Job& job) {
  json plugs = json::array();
  for (const auto& p : job.extra_plugs) plugs.push_back(plugJson(p));
  json j = {{"cad", job.cad},
            {"out_dir", job.out_dir},
            {"exclude_bodies", job.exclude_bodies},
            {"exclude_match", job.exclude_match == ExcludeMatch::Exact ? "exact" : "contains"},
            {"auto_openings", job.auto_openings},
            {"skip_openings", job.skip_openings},
            {"extra_plugs", plugs},
            {"keep", toString(job.keep)},
            {"keep_regions", job.keep_regions},
            {"fluid_name", job.fluid_name},
            {"settings", settingsJson(job.settings)}};
  return j.dump(1);
}

std::string openingsToJson(const std::vector<Opening>& openings) {
  json a = json::array();
  for (const auto& o : openings) a.push_back(openingJson(o));
  return a.dump(1);
}

std::string reportToJson(const Job& job, const Result& r) {
  json openings = json::array();
  for (const auto& o : r.openings) openings.push_back(openingJson(o));
  json regions = json::array();
  for (const auto& reg : r.regions) {
    regions.push_back({{"id", reg.id},
                       {"lump", reg.lump},
                       {"volume_mm3", reg.volume},
                       {"area_mm2", reg.area},
                       {"bbox", bboxJson(reg.bbox)},
                       {"center", reg.center},
                       {"valid", reg.valid},
                       {"ports", reg.ports},
                       {"kept", std::find(r.kept.begin(), r.kept.end(), reg.id) != r.kept.end()}});
  }
  json dropped = json::array();
  for (const auto& d : r.dropped)
    dropped.push_back({{"volume_mm3", d.volume}, {"center", d.center}, {"reason", d.reason}});
  json ports = json::array();
  for (const auto& p : r.port_faces) {
    ports.push_back({{"opening", p.opening},
                     {"region", p.region},
                     {"faces", p.faces},
                     {"area_mm2", p.area},
                     {"centroid", p.centroid},
                     {"outward_normal", p.outward_normal}});
  }
  json j = {{"cad", job.cad},
            {"out_dir", job.out_dir},
            {"job", json::parse(jobToJson(job))},
            {"engine", "occt"},
            {"bodies_used", r.bodies_used},
            {"openings", openings},
            {"envelope", bboxJson(r.envelope)},
            {"lumps", r.lumps},
            {"exterior_lump", r.exterior_lump},
            {"leaking_openings", r.leaking_openings},
            {"dropped_slivers", r.dropped_slivers},
            {"dropped_invalid", dropped},
            {"regions", regions},
            {"kept", r.kept},
            {"fluid_volume_mm3", r.fluid_volume},
            {"port_faces", ports},
            {"gap_fillers", r.gap_fillers.size()},
            {"warnings", r.warnings},
            {"seconds", r.seconds}};
  return j.dump(1);
}

}  // namespace fluidx
