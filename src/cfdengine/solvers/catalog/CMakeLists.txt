# The catalogs: physics as data, with their schemas
list(APPEND RYUJIN_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/Catalog.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Catalog.cpp
)

# Bundled under :/ryujin/solvers/catalog by the app and the tests
list(APPEND RYUJIN_SOLVER_DATA
    ${CMAKE_CURRENT_SOURCE_DIR}/addons.json
    ${CMAKE_CURRENT_SOURCE_DIR}/addons.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/bcPresets.json
    ${CMAKE_CURRENT_SOURCE_DIR}/bcPresets.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/bcTypes.json
    ${CMAKE_CURRENT_SOURCE_DIR}/bcTypes.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/common.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/fields.json
    ${CMAKE_CURRENT_SOURCE_DIR}/fields.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/materials.json
    ${CMAKE_CURRENT_SOURCE_DIR}/materials.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/modules.json
    ${CMAKE_CURRENT_SOURCE_DIR}/modules.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/numerics.json
    ${CMAKE_CURRENT_SOURCE_DIR}/numerics.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/selectors.schema.json
)

set(RYUJIN_CORE_SOURCES ${RYUJIN_CORE_SOURCES} PARENT_SCOPE)
set(RYUJIN_SOLVER_DATA ${RYUJIN_SOLVER_DATA} PARENT_SCOPE)
