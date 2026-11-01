cmake_minimum_required(VERSION 3.16)
project(ryujinTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── Google Test via FetchContent ──────────────────────────────────────────────
include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
# Do not install gtest alongside the app
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# ── Qt6 (Core only — no VTK, no Quick needed for unit tests) ─────────────────
find_package(Qt6 REQUIRED COMPONENTS Core)
qt_standard_project_setup()

# ── Test executable ───────────────────────────────────────────────────────────
# We compile the classes under test directly so the test binary has no dependency on
# the main app target.
qt_add_executable(ryujinTests
    ShellRunnerTest.cpp
    ConfigManagerTest.cpp
    FoamEnvironmentTest.cpp
    FoamJobRunnerTest.cpp
    ProjectManagerTest.cpp
    MeshWorkflowTest.cpp
    FakeFoamInstall.h
    ${CMAKE_SOURCE_DIR}/src/ShellRunner.h
    ${CMAKE_SOURCE_DIR}/src/ShellRunner.cpp
    ${CMAKE_SOURCE_DIR}/src/ConfigManager.h
    ${CMAKE_SOURCE_DIR}/src/ConfigManager.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/FoamEnvironment.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/FoamEnvironment.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/FoamVariant.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/FoamVariant.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/FoamJobRunner.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/FoamJobRunner.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/CaseModel.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/CaseModel.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/DictRenderer.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/DictRenderer.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/CaseWriter.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/CaseWriter.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/CheckMeshReport.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/SurfaceCheckReport.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/CheckMeshReport.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/SurfaceCheckReport.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/StlFile.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/StlFile.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/MeshWorkflow.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/MeshWorkflow.cpp
    ${CMAKE_SOURCE_DIR}/src/ProjectManager.h
    ${CMAKE_SOURCE_DIR}/src/ProjectManager.cpp
    ${CMAKE_SOURCE_DIR}/src/Logger.h
    ${CMAKE_SOURCE_DIR}/src/Logger.cpp
)

target_include_directories(ryujinTests PRIVATE ${CMAKE_SOURCE_DIR}/src)

target_link_libraries(ryujinTests
    PRIVATE GTest::gtest_main
    PRIVATE Qt6::Core
    PRIVATE pantor::inja
)

# ── CTest discovery ───────────────────────────────────────────────────────────
include(GoogleTest)
gtest_discover_tests(ryujinTests)
