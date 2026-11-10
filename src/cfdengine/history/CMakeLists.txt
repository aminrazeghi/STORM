# Operations, snapshots, the undo history, and Export for HPC
list(APPEND RYUJIN_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/History.h
    ${CMAKE_CURRENT_SOURCE_DIR}/History.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Operation.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Operation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Operations.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Operations.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ProjectExport.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ProjectExport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Snapshot.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Snapshot.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ZipArchive.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ZipArchive.cpp
)
set(RYUJIN_CORE_SOURCES ${RYUJIN_CORE_SOURCES} PARENT_SCOPE)
