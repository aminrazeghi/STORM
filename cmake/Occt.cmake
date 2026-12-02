# OpenCASCADE reads STEP files for Geometry's import (src/cfdengine/StepToStl.cpp).
#
# Optional: without it the import offers STL and OBJ only. STORM_WITH_STEP=OFF leaves it out
# even when found. OCCT 7.8 moved STEP into TKDESTEP; earlier releases have TKSTEP and
# TKXDESTEP, so either set is accepted.
#
# Sets STORM_HAS_OCCT and STORM_OCCT_LIBRARIES.

option(STORM_WITH_STEP "Read STEP files with OpenCASCADE, when it is found" ON)
set(STORM_HAS_OCCT OFF)
set(STORM_OCCT_LIBRARIES "")

if(STORM_WITH_STEP)
    find_package(OpenCASCADE CONFIG QUIET)
    if(OpenCASCADE_FOUND)
        set(_occt_common TKBO TKShHealing TKXCAF TKLCAF TKCAF TKMesh TKBRep TKTopAlgo TKGeomAlgo TKGeomBase TKG3d TKG2d TKMath TKernel TKXSBase)
        if(TARGET TKDESTEP)
            set(STORM_OCCT_LIBRARIES TKDESTEP ${_occt_common})
        elseif(TARGET TKSTEP AND TARGET TKXDESTEP)
            set(STORM_OCCT_LIBRARIES TKXDESTEP TKSTEP ${_occt_common})
        endif()
        foreach(_lib IN LISTS STORM_OCCT_LIBRARIES)
            if(NOT TARGET ${_lib})
                set(STORM_OCCT_LIBRARIES "")
                break()
            endif()
        endforeach()
    endif()
    if(STORM_OCCT_LIBRARIES)
        set(STORM_HAS_OCCT ON)
        message(STATUS "STEP import: OpenCASCADE ${OpenCASCADE_VERSION} (${OpenCASCADE_DIR})")
    else()
        message(STATUS "STEP import: off, OpenCASCADE with its STEP and XCAF libraries was not found")
    endif()
endif()

# The app and the tests compile the converter, so both link it
function(storm_link_occt target)
    if(STORM_HAS_OCCT)
        target_link_libraries(${target} PRIVATE ${STORM_OCCT_LIBRARIES})
        target_include_directories(${target} SYSTEM PRIVATE ${OpenCASCADE_INCLUDE_DIR})
        target_compile_definitions(${target} PRIVATE STORM_HAS_OCCT)
    endif()
endfunction()
