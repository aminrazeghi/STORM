# The catalogs: physics as data, with their schemas
list(APPEND STORM_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/Catalog.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Catalog.cpp
)

# Bundled under :/storm/solvers/catalog by the app and the tests
list(APPEND STORM_SOLVER_DATA
    ${CMAKE_CURRENT_SOURCE_DIR}/addons.json
    ${CMAKE_CURRENT_SOURCE_DIR}/addons.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/bcPresets.json
    ${CMAKE_CURRENT_SOURCE_DIR}/bcPresets.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/bcTypes.json
    ${CMAKE_CURRENT_SOURCE_DIR}/bcTypes.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/common.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/fields.json
    ${CMAKE_CURRENT_SOURCE_DIR}/fields.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/fluids.json
    ${CMAKE_CURRENT_SOURCE_DIR}/fluids.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/materials.json
    ${CMAKE_CURRENT_SOURCE_DIR}/materials.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/modules.json
    ${CMAKE_CURRENT_SOURCE_DIR}/modules.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/numerics.json
    ${CMAKE_CURRENT_SOURCE_DIR}/numerics.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/selectors.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/solids.json
    ${CMAKE_CURRENT_SOURCE_DIR}/solids.schema.json
)

set(STORM_CORE_SOURCES ${STORM_CORE_SOURCES} PARENT_SCOPE)
set(STORM_SOLVER_DATA ${STORM_SOLVER_DATA} PARENT_SCOPE)
