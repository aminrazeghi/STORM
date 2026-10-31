# Sources for the QML module (excludes main.cpp / Application which live in qt_add_executable)
set(APP_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/VtkViewport.h
    ${CMAKE_CURRENT_SOURCE_DIR}/VtkViewport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ShellRunner.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ShellRunner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ConfigManager.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ConfigManager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CurrentProject.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CurrentProject.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ProjectViewItemModel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ProjectViewItemModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ReadSTL.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ReadSTL.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ProjectManager.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ProjectManager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Logger.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Logger.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cfdengine/FoamEnvironment.h
    ${CMAKE_CURRENT_SOURCE_DIR}/cfdengine/FoamEnvironment.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cfdengine/FoamVariant.h
    ${CMAKE_CURRENT_SOURCE_DIR}/cfdengine/FoamVariant.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cfdengine/FoamJobRunner.h
    ${CMAKE_CURRENT_SOURCE_DIR}/cfdengine/FoamJobRunner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cfdengine/CaseModel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/cfdengine/CaseModel.cpp
)
set(APP_SOURCES ${APP_SOURCES} PARENT_SCOPE)
