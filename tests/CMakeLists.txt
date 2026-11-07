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
    SolverRegistryTest.cpp
    PhysicsSetupTest.cpp
    CfMeshTest.cpp
    FluidDomainTest.cpp
    JsonSchemaCheck.h
    FakeFoamInstall.h
    ${CMAKE_SOURCE_DIR}/src/ShellRunner.h
    ${CMAKE_SOURCE_DIR}/src/ShellRunner.cpp
    ${CMAKE_SOURCE_DIR}/src/ConfigManager.h
    ${CMAKE_SOURCE_DIR}/src/ConfigManager.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/FoamEnvironment.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/FoamEnvironment.cpp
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
    ${CMAKE_SOURCE_DIR}/src/cfdengine/VtmReader.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/VtmReader.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/FluidDomain.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/FluidDomain.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/MeshWorkflow.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/MeshWorkflow.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/PhysicsSetup.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/PhysicsSetup.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/Command.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/DictBuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/DictBuilder.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ForkAdapter.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ForkAdapter.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/IPhysicsModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ISolver.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/Issue.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ModuleFactory.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ModuleFactory.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/Region.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/Region.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverBase.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverBase.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverDefinition.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverDefinition.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverFamilies.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverFamilies.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverRegistry.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverRegistry.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/CompressibleFlowModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/CompressibleFlowModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/DriftFluxModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/DriftFluxModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/EnergyModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/EnergyModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/FieldFile.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/FieldFile.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/GravityModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/GravityModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/IncompressibleFlowModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/IncompressibleFlowModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/MultiphaseEulerModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/MultiphaseEulerModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/RheologyModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/RheologyModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/SolidEnergyModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/SolidEnergyModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/TurbulenceModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/TurbulenceModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/VoFModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/VoFModule.h
    ${CMAKE_SOURCE_DIR}/src/ProjectManager.h
    ${CMAKE_SOURCE_DIR}/src/ProjectManager.cpp
    ${CMAKE_SOURCE_DIR}/src/Logger.h
    ${CMAKE_SOURCE_DIR}/src/Logger.cpp
)

target_include_directories(ryujinTests PRIVATE ${CMAKE_SOURCE_DIR}/src)

qt_add_resources(ryujinTests "solvers"
    PREFIX "/ryujin/solvers"
    BASE ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers
    FILES ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/solvers.json
)
# The schema is checked against the registry in the tests, from the source tree
target_compile_definitions(ryujinTests PRIVATE
    RYUJIN_SOLVERS_DIR="${CMAKE_SOURCE_DIR}/src/cfdengine/solvers")

target_link_libraries(ryujinTests
    PRIVATE GTest::gtest_main
    PRIVATE Qt6::Core
    PRIVATE pantor::inja
)
if(RYUJIN_HAS_FLUIDX)
    target_link_libraries(ryujinTests PRIVATE ryujin_fluidx)
endif()

# ── CTest discovery ───────────────────────────────────────────────────────────
include(GoogleTest)
gtest_discover_tests(ryujinTests)
