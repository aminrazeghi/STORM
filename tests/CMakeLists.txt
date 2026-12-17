cmake_minimum_required(VERSION 3.16)
project(stormTests LANGUAGES CXX)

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
find_package(Qt6 REQUIRED COMPONENTS Core Network)
qt_standard_project_setup()

# ── Test executable ───────────────────────────────────────────────────────────
# We compile the classes under test directly so the test binary has no dependency on
# the main app target.
qt_add_executable(stormTests
    ShellRunnerTest.cpp
    PlotPathTest.cpp
    GeometryConverterTest.cpp
    PackagingTest.cpp
    UpdateCheckTest.cpp
    AppImageUpdateTest.cpp
    InstallerUpdateTest.cpp
    VoFChecksTest.cpp
    AnimationFramesTest.cpp
    CadOrientationTest.cpp
    PlaneSplitTest.cpp
    FileAssociationTest.cpp
    SystemMemoryTest.cpp
    ReadCounterTest.cpp
    WriteSettingsTest.cpp
    CommandLineTest.cpp
    SceneObjectsTest.cpp
    PolyMeshFilesTest.cpp
    ConfigManagerTest.cpp
    FoamEnvironmentTest.cpp
    FoamJobRunnerTest.cpp
    ProjectManagerTest.cpp
    MeshWorkflowTest.cpp
    MeshRegionTest.cpp
    MeshImportTest.cpp
    SolverRegistryTest.cpp
    PhysicsSetupTest.cpp
    CatalogTest.cpp
    BlueprintInterpreterTest.cpp
    CaseSetupTest.cpp
    CaseLayoutTest.cpp
    StepPipelineTest.cpp
    CaseSliceTest.cpp
    ParametersTest.cpp
    MeshParametersTest.cpp
    SelectorTest.cpp
    HistoryTest.cpp
    NumericsOverridesTest.cpp
    SolverLogParserTest.cpp
    ResidualHistoryTest.cpp
    SimulationRunnerTest.cpp
    ResultsViewTest.cpp
    SeedSourceTest.cpp
    MonitorsTest.cpp
    AxisLabelsTest.cpp
    ProjectExportTest.cpp
    TerminalLauncherTest.cpp
    ExampleProjectsTest.cpp
    SolverCases.h
    CfMeshTest.cpp
    FluidDomainTest.cpp
    FakeFoamInstall.h
    # src/ classes that need only Qt Core, listed by src/CMakeLists.txt and its subdirectories
    ${STORM_CORE_SOURCES}
)

target_include_directories(stormTests PRIVATE ${CMAKE_SOURCE_DIR}/src)

qt_add_resources(stormTests "solvers"
    PREFIX "/storm/solvers"
    BASE ${STORM_SOLVER_DATA_BASE}
    FILES ${STORM_SOLVER_DATA}
)
# The schema is checked against the registry in the tests, from the source tree
target_compile_definitions(stormTests PRIVATE
    STORM_SOLVERS_DIR="${CMAKE_SOURCE_DIR}/src/cfdengine/solvers"
    STORM_TEST_LOGS_DIR="${CMAKE_SOURCE_DIR}/tests/logs"
    STORM_TEST_MONITORS_DIR="${CMAKE_SOURCE_DIR}/tests/monitors"
    STORM_TEST_MESHES_DIR="${CMAKE_SOURCE_DIR}/tests/meshes"
    STORM_TEST_BENCHMARKS_DIR="${CMAKE_SOURCE_DIR}/tests/benchmarks"
    STORM_TEST_CAD_DIR="${CMAKE_SOURCE_DIR}/data/cad"
    STORM_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    STORM_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples")

target_link_libraries(stormTests
    PRIVATE GTest::gtest_main
    PRIVATE Qt6::Core
    PRIVATE Qt6::Network
    PRIVATE pantor::inja
)
if(WIN32)
    target_link_libraries(stormTests PRIVATE psapi)
endif()
if(STORM_HAS_FLUIDX)
    target_link_libraries(stormTests PRIVATE storm_fluidx)
endif()
storm_link_occt(stormTests)

# ── CTest discovery ───────────────────────────────────────────────────────────
include(GoogleTest)
gtest_discover_tests(stormTests)
