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
    GeometryConverterTest.cpp
    SystemMemoryTest.cpp
    ReadCounterTest.cpp
    WriteSettingsTest.cpp
    CommandLineTest.cpp
    PolyMeshFilesTest.cpp
    ConfigManagerTest.cpp
    FoamEnvironmentTest.cpp
    FoamJobRunnerTest.cpp
    ProjectManagerTest.cpp
    MeshWorkflowTest.cpp
    MeshImportTest.cpp
    SolverRegistryTest.cpp
    PhysicsSetupTest.cpp
    CatalogTest.cpp
    BlueprintInterpreterTest.cpp
    CaseSetupTest.cpp
    CaseLayoutTest.cpp
    StepPipelineTest.cpp
    CaseSliceTest.cpp
    SelectorTest.cpp
    HistoryTest.cpp
    NumericsOverridesTest.cpp
    SolverLogParserTest.cpp
    ResidualHistoryTest.cpp
    SimulationRunnerTest.cpp
    ResultsViewTest.cpp
    MonitorsTest.cpp
    ProjectExportTest.cpp
    TerminalLauncherTest.cpp
    SolverCases.h
    CfMeshTest.cpp
    FluidDomainTest.cpp
    FakeFoamInstall.h
    # src/ classes that need only Qt Core, listed by src/CMakeLists.txt and its subdirectories
    ${RYUJIN_CORE_SOURCES}
)

target_include_directories(ryujinTests PRIVATE ${CMAKE_SOURCE_DIR}/src)

qt_add_resources(ryujinTests "solvers"
    PREFIX "/ryujin/solvers"
    BASE ${RYUJIN_SOLVER_DATA_BASE}
    FILES ${RYUJIN_SOLVER_DATA}
)
# The schema is checked against the registry in the tests, from the source tree
target_compile_definitions(ryujinTests PRIVATE
    RYUJIN_SOLVERS_DIR="${CMAKE_SOURCE_DIR}/src/cfdengine/solvers"
    RYUJIN_TEST_LOGS_DIR="${CMAKE_SOURCE_DIR}/tests/logs"
    RYUJIN_TEST_MONITORS_DIR="${CMAKE_SOURCE_DIR}/tests/monitors"
    RYUJIN_TEST_MESHES_DIR="${CMAKE_SOURCE_DIR}/tests/meshes")

target_link_libraries(ryujinTests
    PRIVATE GTest::gtest_main
    PRIVATE Qt6::Core
    PRIVATE pantor::inja
)
if(WIN32)
    target_link_libraries(ryujinTests PRIVATE psapi)
endif()
if(RYUJIN_HAS_FLUIDX)
    target_link_libraries(ryujinTests PRIVATE ryujin_fluidx)
endif()
ryujin_link_occt(ryujinTests)

# ── CTest discovery ───────────────────────────────────────────────────────────
include(GoogleTest)
gtest_discover_tests(ryujinTests)
