# The project's physics: scope tree, value store, and CaseSetup
list(APPEND RYUJIN_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/CaseSetup.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CaseSetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ScopePath.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ScopeTree.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ScopeTree.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ValueStore.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ValueStore.cpp
)
set(RYUJIN_CORE_SOURCES ${RYUJIN_CORE_SOURCES} PARENT_SCOPE)
