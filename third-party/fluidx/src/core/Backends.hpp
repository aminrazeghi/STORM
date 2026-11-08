// Internal: backend constructors used by the factory. Not part of the public API.
#pragma once

#include <filesystem>
#include <memory>

#include "fluidx/Extractor.hpp"

namespace fluidx {

#ifdef FLUIDX_HAS_OCCT
std::unique_ptr<IFluidExtractor> createBrepExtractor(const std::filesystem::path& input);
#endif
#ifdef FLUIDX_HAS_VTK
std::unique_ptr<IFluidExtractor> createMeshExtractor(const std::filesystem::path& input);
#endif

}  // namespace fluidx
