# fluidx extracts the fluid domain of a solid part: Geometry's Fluid Domain section.
#
# Built from third-party/fluidx, a copy of fluidx's library whose dependencies (nlohmann_json,
# eigen, pmp-library) are Ryujin's submodules, so `git submodule update --init` is all a build
# needs. RYUJIN_FLUIDX_DIR can name another checkout with the same layout, such as fluidx's
# own repository; empty builds without it. Only its mesh backend, which reads STL with VTK
# and fills holes with PMP, is built: OpenCASCADE is not needed. Without fluidx the section
# says the feature is not in this build.
#
# Defines the static library ryujin_fluidx and sets RYUJIN_HAS_FLUIDX.

set(_ryujin_fluidx_default "")
if(EXISTS "${CMAKE_SOURCE_DIR}/third-party/fluidx/include/fluidx/Extractor.hpp")
    set(_ryujin_fluidx_default "${CMAKE_SOURCE_DIR}/third-party/fluidx")
endif()
set(RYUJIN_FLUIDX_DIR "${_ryujin_fluidx_default}" CACHE PATH
    "Checkout of fluidx, for extracting fluid domains; empty builds without it")

set(RYUJIN_HAS_FLUIDX OFF)

function(ryujin_add_fluidx dir)
    set(third "${dir}/third_party")
    foreach(probe include/fluidx/Extractor.hpp src/mesh/MeshFluidExtractor.cpp
                  third_party/nlohmann_json/include/nlohmann/json.hpp third_party/eigen/Eigen/Core
                  third_party/pmp-library/CMakeLists.txt)
        if(NOT EXISTS "${dir}/${probe}")
            message(FATAL_ERROR "RYUJIN_FLUIDX_DIR (${dir}) has no ${probe}. "
                                "Run git submodule update --init --recursive (in Ryujin for "
                                "third-party/fluidx, else in that checkout), or set it empty.")
        endif()
    endforeach()

    # PMP only needs Eigen's headers: a config that points at them stands in for Eigen's
    # own CMake project
    set(eigenConfig "${CMAKE_BINARY_DIR}/fluidx-eigen")
    file(MAKE_DIRECTORY "${eigenConfig}")
    file(WRITE "${eigenConfig}/Eigen3Config.cmake"
"set(Eigen3_FOUND TRUE)
set(EIGEN3_VERSION_STRING \"3.4.0\")
set(Eigen3_VERSION \"3.4.0\")
if(NOT TARGET Eigen3::Eigen)
  add_library(Eigen3::Eigen INTERFACE IMPORTED)
  set_target_properties(Eigen3::Eigen PROPERTIES INTERFACE_INCLUDE_DIRECTORIES \"${third}/eigen\")
endif()
")
    file(WRITE "${eigenConfig}/Eigen3ConfigVersion.cmake"
"set(PACKAGE_VERSION \"3.4.0\")
set(PACKAGE_VERSION_COMPATIBLE TRUE)
if(PACKAGE_FIND_VERSION VERSION_EQUAL PACKAGE_VERSION)
  set(PACKAGE_VERSION_EXACT TRUE)
endif()
")
    set(Eigen3_DIR "${eigenConfig}")
    set(EIGEN3_INCLUDE_DIR "${third}/eigen")

    # Normal variables, honoured by PMP's options and kept to this function
    set(PMP_BUILD_EXAMPLES OFF)
    set(PMP_BUILD_TESTS OFF)
    set(PMP_BUILD_DOCS OFF)
    set(PMP_BUILD_VIS OFF)
    set(PMP_INSTALL OFF)
    set(PMP_STRICT_COMPILATION OFF)
    set(BUILD_SHARED_LIBS OFF)
    add_subdirectory("${third}/pmp-library" "${CMAKE_BINARY_DIR}/fluidx/pmp" EXCLUDE_FROM_ALL)
    target_compile_options(pmp PRIVATE -w)
    set_target_properties(pmp PROPERTIES POSITION_INDEPENDENT_CODE ON)

    file(GLOB sources CONFIGURE_DEPENDS "${dir}/src/core/*.cpp" "${dir}/src/mesh/*.cpp")
    add_library(ryujin_fluidx STATIC ${sources})
    target_include_directories(ryujin_fluidx
        PUBLIC "${dir}/include"
        PRIVATE "${third}/nlohmann_json/include" "${third}/pmp-library/src")
    target_compile_definitions(ryujin_fluidx PRIVATE FLUIDX_HAS_VTK=1)
    target_compile_definitions(ryujin_fluidx INTERFACE RYUJIN_HAS_FLUIDX=1)
    target_compile_features(ryujin_fluidx PUBLIC cxx_std_17)
    set_target_properties(ryujin_fluidx PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(ryujin_fluidx PRIVATE pmp
        VTK::CommonCore VTK::CommonDataModel VTK::FiltersCore VTK::IOGeometry)
endfunction()

if(RYUJIN_FLUIDX_DIR)
    ryujin_add_fluidx("${RYUJIN_FLUIDX_DIR}")
    set(RYUJIN_HAS_FLUIDX ON)
    message(STATUS "Ryujin: fluid domain extraction from ${RYUJIN_FLUIDX_DIR}")
else()
    message(STATUS "Ryujin: no RYUJIN_FLUIDX_DIR, so no fluid domain extraction")
endif()
