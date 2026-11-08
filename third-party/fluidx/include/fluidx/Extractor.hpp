// Public entry points: the extractor interface, backend factory, config I/O and STL output.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "fluidx/Config.hpp"
#include "fluidx/Geometry.hpp"
#include "fluidx/Result.hpp"

namespace fluidx {

class IFluidExtractor {
 public:
  virtual ~IFluidExtractor() = default;

  // Full pipeline: find the wetted surface, cap openings, validate, write outputs to outDir.
  virtual ExtractionResult extract(const ExtractionConfig& config,
                                   const std::filesystem::path& outDir) = 0;

  // Opening detection only (used by `fluidx openings`). Fills in signatures and,
  // when config.autoOpenings is set, suggested openings with confidence.
  virtual ExtractionResult detectOpenings(const ExtractionConfig& config) = 0;

  virtual std::string backendName() const = 0;
};

// Picks the backend by file extension: .step/.stp/.brep/.brp -> B-rep, .stl -> mesh.
// Returns nullptr and sets *error if the extension is unknown or the backend is not built.
std::unique_ptr<IFluidExtractor> makeExtractor(const std::filesystem::path& input,
                                               std::string* error = nullptr);

// Config I/O (case.json). Throws std::runtime_error on malformed JSON.
ExtractionConfig loadConfig(const std::filesystem::path& path);
void saveConfig(const ExtractionConfig& config, const std::filesystem::path& path);
ExtractionConfig configFromJson(const std::string& json);
std::string configToJson(const ExtractionConfig& config);

// Reads an ASCII or binary STL file into a welded TriangleMesh (coincident vertices
// are merged exactly). Independent of VTK. Returns false and sets `error` on failure.
bool readStlFile(const std::filesystem::path& path, TriangleMesh& out, std::string& error);

// One named solid of the multi-solid ASCII STL. Triangles index a shared point array.
struct NamedSolid {
  std::string name;
  std::vector<std::array<std::uint32_t, 3>> triangles;
};

// Writes "solid <name> ... endsolid <name>" blocks. Facet normals are computed from
// the triangle winding. Throws std::runtime_error if the file cannot be written.
void writeMultiSolidAsciiStl(const std::filesystem::path& path,
                             const std::vector<Point3>& points,
                             const std::vector<NamedSolid>& solids);

}  // namespace fluidx
