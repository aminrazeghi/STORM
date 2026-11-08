#include <algorithm>
#include <cctype>
#include <string>

#include "fluidx/Extractor.hpp"
#include "Backends.hpp"

namespace fluidx {

std::unique_ptr<IFluidExtractor> makeExtractor(const std::filesystem::path& input, std::string* error) {
  std::string ext = input.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

  auto fail = [error](const std::string& msg) -> std::unique_ptr<IFluidExtractor> {
    if (error) *error = msg;
    return nullptr;
  };

  if (ext == ".step" || ext == ".stp" || ext == ".brep" || ext == ".brp") {
#ifdef FLUIDX_HAS_OCCT
    return createBrepExtractor(input);
#else
    return fail("the B-rep (OpenCASCADE) backend was not built: " + input.string());
#endif
  }
  if (ext == ".stl") {
#ifdef FLUIDX_HAS_VTK
    return createMeshExtractor(input);
#else
    return fail("the mesh (VTK) backend was not built: " + input.string());
#endif
  }
  return fail("unsupported input file type '" + ext + "' (expected .step, .stp, .brep, .brp or .stl)");
}

}  // namespace fluidx
