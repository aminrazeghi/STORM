#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "fluidx/Config.hpp"
#include "fluidx/Extractor.hpp"
#include "fluidx/Result.hpp"

namespace fluidx {

using nlohmann::json;

std::string toString(Mode m) { return m == Mode::Exact ? "exact" : "snappy"; }

std::string toString(CapMethod m) {
  switch (m) {
    case CapMethod::Auto: return "auto";
    case CapMethod::Planar: return "planar";
    case CapMethod::Fill: return "fill";
    case CapMethod::Disc: return "disc";
  }
  return "auto";
}

namespace {
std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}
}  // namespace

std::optional<Mode> parseMode(const std::string& s) {
  const std::string l = lower(s);
  if (l == "exact") return Mode::Exact;
  if (l == "snappy") return Mode::Snappy;
  return std::nullopt;
}

std::optional<CapMethod> parseCapMethod(const std::string& s) {
  const std::string l = lower(s);
  if (l == "auto") return CapMethod::Auto;
  if (l == "planar") return CapMethod::Planar;
  if (l == "fill") return CapMethod::Fill;
  if (l == "disc") return CapMethod::Disc;
  return std::nullopt;
}

namespace {

Point3 pointFromJson(const json& j, const std::string& what) {
  if (!j.is_array() || j.size() != 3 || !j[0].is_number() || !j[1].is_number() || !j[2].is_number()) {
    throw std::runtime_error(what + " must be an array of three numbers [x, y, z]");
  }
  return {j[0].get<double>(), j[1].get<double>(), j[2].get<double>()};
}

json pointToJson(const Point3& p) { return json::array({p.x, p.y, p.z}); }

}  // namespace

ExtractionConfig configFromJson(const std::string& text) {
  const json j = json::parse(text);
  ExtractionConfig c;
  if (j.contains("seed") && !j["seed"].is_null()) c.seed = pointFromJson(j["seed"], "seed");

  if (j.contains("openings")) {
    for (const auto& o : j["openings"]) {
      RimPoint r;
      r.point = pointFromJson(o.at("point"), "openings[].point");
      r.patch = o.at("patch").get<std::string>();
      r.type = o.value("type", std::string("patch"));
      c.openings.push_back(r);
    }
  }

  if (j.contains("mode")) {
    auto m = parseMode(j["mode"].get<std::string>());
    if (!m) throw std::runtime_error("unknown mode: " + j["mode"].get<std::string>());
    c.mode = *m;
  }
  if (j.contains("cap")) {
    auto m = parseCapMethod(j["cap"].get<std::string>());
    if (!m) throw std::runtime_error("unknown cap method: " + j["cap"].get<std::string>());
    c.cap = *m;
  }
  c.planarTolerance = j.value("planarTolerance", c.planarTolerance);
  c.discFactor = j.value("discFactor", c.discFactor);
  c.featureAngleDeg = j.value("featureAngleDeg", c.featureAngleDeg);
  c.cellSize = j.value("cellSize", c.cellSize);
  c.autoOpenings = j.value("autoOpenings", c.autoOpenings);
  c.linearDeflection = j.value("linearDeflection", c.linearDeflection);
  c.angularDeflection = j.value("angularDeflection", c.angularDeflection);
  c.wallsName = j.value("walls", c.wallsName);
  return c;
}

std::string configToJson(const ExtractionConfig& c) {
  json j;
  if (c.seed) j["seed"] = pointToJson(*c.seed);
  j["mode"] = toString(c.mode);
  j["cap"] = toString(c.cap);
  json openings = json::array();
  for (const auto& o : c.openings) {
    openings.push_back({{"point", pointToJson(o.point)}, {"patch", o.patch}, {"type", o.type}});
  }
  j["openings"] = openings;
  j["planarTolerance"] = c.planarTolerance;
  j["discFactor"] = c.discFactor;
  j["featureAngleDeg"] = c.featureAngleDeg;
  j["cellSize"] = c.cellSize;
  j["autoOpenings"] = c.autoOpenings;
  j["linearDeflection"] = c.linearDeflection;
  j["angularDeflection"] = c.angularDeflection;
  j["walls"] = c.wallsName;
  return j.dump(2) + "\n";
}

ExtractionConfig loadConfig(const std::filesystem::path& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open config: " + path.string());
  std::stringstream ss;
  ss << in.rdbuf();
  return configFromJson(ss.str());
}

void saveConfig(const ExtractionConfig& config, const std::filesystem::path& path) {
  std::ofstream out(path);
  if (!out) throw std::runtime_error("cannot write config: " + path.string());
  out << configToJson(config);
}

// ---------------------------------------------------------------- ExtractionResult

bool ExtractionResult::hasErrors() const {
  return std::any_of(issues.begin(), issues.end(),
                     [](const Issue& i) { return i.severity == Issue::Severity::Error; });
}

namespace {
const char* severityName(Issue::Severity s) {
  switch (s) {
    case Issue::Severity::Info: return "info";
    case Issue::Severity::Warning: return "warning";
    case Issue::Severity::Error: return "error";
  }
  return "info";
}
}  // namespace

std::string ExtractionResult::toJson() const {
  json j;
  j["ok"] = ok;
  j["backend"] = report.backend;
  j["mode"] = report.mode;

  json ops = json::array();
  for (const auto& o : openings) {
    json e;
    e["id"] = o.id;
    e["name"] = o.name;
    e["type"] = o.type;
    e["method"] = toString(o.methodUsed);
    e["diameter"] = o.diameter;
    e["perimeter"] = o.perimeter;
    e["planarityDeviation"] = o.planarityDeviation;
    e["centroid"] = pointToJson(o.centroid);
    e["normal"] = pointToJson(o.normal);
    e["matchDistance"] = o.matchDistance;
    e["suggestedOnly"] = o.suggestedOnly;
    e["confidence"] = o.confidence;
    ops.push_back(e);
  }
  j["openings"] = ops;

  j["totals"] = {
      {"wettedFaces", report.wettedFaceCount},
      {"volume", report.volume},
      {"area", report.area},
      {"watertight", report.watertight},
      {"manifold", report.manifold},
      {"consistentOrientation", report.consistentOrientation},
  };
  if (report.locationInMesh) j["locationInMesh"] = pointToJson(*report.locationInMesh);
  else j["locationInMesh"] = nullptr;

  json warnings = json::array();
  json issueList = json::array();
  for (const auto& i : issues) {
    json e = {{"severity", severityName(i.severity)}, {"message", i.message}};
    if (i.location) e["location"] = pointToJson(*i.location);
    issueList.push_back(e);
    if (i.severity == Issue::Severity::Warning) warnings.push_back(i.message);
  }
  j["issues"] = issueList;
  j["warnings"] = warnings;

  json timings = json::object();
  for (const auto& [k, v] : report.timingsSeconds) timings[k] = v;
  j["timings"] = timings;

  auto path = [](const std::optional<std::filesystem::path>& p) -> json {
    return p ? json(p->string()) : json(nullptr);
  };
  j["outputs"] = {{"stl", path(stlPath)}, {"brep", path(brepPath)}, {"step", path(stepPath)}};
  return j.dump(2) + "\n";
}

}  // namespace fluidx
