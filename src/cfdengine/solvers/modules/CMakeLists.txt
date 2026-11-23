# Physics modules: the dictionary entries each module writes
list(APPEND RYUJIN_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/CompressibleFlowModule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CompressibleFlowModule.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DriftFluxModule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/EnergyModule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/EnergyModule.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/GravityModule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/GravityModule.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/IncompressibleFlowModule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/IncompressibleFlowModule.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MultiphaseEulerModule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/RheologyModule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/RheologyModule.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SolidEnergyModule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/TurbulenceModule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/TurbulenceModule.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/VoFModule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/VoFModule.cpp
)
set(RYUJIN_CORE_SOURCES ${RYUJIN_CORE_SOURCES} PARENT_SCOPE)
