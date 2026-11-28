# fluidx extracts the fluid volume enclosed by the solid parts of a CAD assembly: Geometry's
# Fluid Domain section, on a STEP file imported into the project.
#
# Built from third-party/fluidx, a copy of fluidx's library (see its STORM.md), with
# OpenCASCADE 7.8 or newer, which cmake/Occt.cmake finds first. Its JSON is the
# nlohmann/json header inja bundles. Without OpenCASCADE, or with an older one, STORM is
# built without it, and the section says the feature is not in this build.
#
# Defines storm_fluidx (the pipeline, Qt-free, for the app and the tests) and
# storm_fluidx_vtk (OCCT shapes to vtkPolyData, for the app's view), and sets
# STORM_HAS_FLUIDX. Linking storm_fluidx defines STORM_HAS_FLUIDX for the code.

option(STORM_REQUIRE_FLUIDX "Fail to configure without the fluid domain (the packages pass it)" OFF)
set(STORM_HAS_FLUIDX OFF)
set(_fluidx "${CMAKE_SOURCE_DIR}/third-party/fluidx")
set(_fluidx_occt TKernel TKMath TKBRep TKG2d TKG3d TKGeomBase TKGeomAlgo TKTopAlgo TKPrim TKBO
    TKBool TKShHealing TKOffset TKMesh TKLCAF TKCAF TKXCAF TKDE TKXSBase TKDESTEP TKDEIGES TKDESTL)

if(NOT EXISTS "${_fluidx}/core/include/fluidx/fluidx.hpp")
    message(STATUS "Fluid domain: off, ${_fluidx} has no fluidx")
elseif(NOT STORM_HAS_OCCT)
    message(STATUS "Fluid domain: off, it needs OpenCASCADE")
elseif(OpenCASCADE_VERSION VERSION_LESS 7.8)
    message(STATUS "Fluid domain: off, it needs OpenCASCADE 7.8 or newer, not ${OpenCASCADE_VERSION}")
else()
    set(_missing "")
    foreach(_lib IN LISTS _fluidx_occt)
        if(NOT TARGET ${_lib})
            list(APPEND _missing ${_lib})
        endif()
    endforeach()
    if(_missing)
        message(STATUS "Fluid domain: off, OpenCASCADE has no ${_missing}")
    else()
        set(STORM_HAS_FLUIDX ON)
    endif()
endif()

if(STORM_REQUIRE_FLUIDX AND NOT STORM_HAS_FLUIDX)
    message(FATAL_ERROR "STORM_REQUIRE_FLUIDX is on, but the fluid domain cannot be built (see above)")
endif()

if(STORM_HAS_FLUIDX)
    file(GLOB _fluidx_sources CONFIGURE_DEPENDS "${_fluidx}/core/src/*.cpp")
    add_library(storm_fluidx STATIC ${_fluidx_sources})
    target_include_directories(storm_fluidx PUBLIC "${_fluidx}/core/include")
    target_include_directories(storm_fluidx SYSTEM PUBLIC ${OpenCASCADE_INCLUDE_DIR})
    target_include_directories(storm_fluidx SYSTEM PRIVATE "${CMAKE_SOURCE_DIR}/third-party/inja/third_party/include")
    target_link_libraries(storm_fluidx PUBLIC ${_fluidx_occt})
    target_compile_definitions(storm_fluidx INTERFACE STORM_HAS_FLUIDX=1)
    # fluidx uses M_PI, which MSVC defines only on request; and no min/max macros from windows.h
    target_compile_definitions(storm_fluidx PUBLIC $<$<CXX_COMPILER_ID:MSVC>:_USE_MATH_DEFINES NOMINMAX>)
    target_compile_features(storm_fluidx PUBLIC cxx_std_17)
    set_target_properties(storm_fluidx PROPERTIES POSITION_INDEPENDENT_CODE ON)
    # Its own code, not STORM's: warnings are fluidx's to fix
    target_compile_options(storm_fluidx PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-w> $<$<CXX_COMPILER_ID:MSVC>:/W0 /bigobj>)

    add_library(storm_fluidx_vtk STATIC "${_fluidx}/vtk/src/shape_to_vtk.cpp")
    target_include_directories(storm_fluidx_vtk PUBLIC "${_fluidx}/vtk/include")
    target_link_libraries(storm_fluidx_vtk PUBLIC storm_fluidx VTK::CommonCore VTK::CommonDataModel)
    set_target_properties(storm_fluidx_vtk PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_compile_options(storm_fluidx_vtk PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-w> $<$<CXX_COMPILER_ID:MSVC>:/W0>)
    message(STATUS "Fluid domain: fluidx with OpenCASCADE ${OpenCASCADE_VERSION}")
endif()
