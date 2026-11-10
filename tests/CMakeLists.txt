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
    CatalogTest.cpp
    BlueprintInterpreterTest.cpp
    CaseSetupTest.cpp
    CaseLayoutTest.cpp
    StepPipelineTest.cpp
    CaseSliceTest.cpp
    HistoryTest.cpp
    NumericsOverridesTest.cpp
    SolverLogParserTest.cpp
    SimulationRunnerTest.cpp
    ResultsViewTest.cpp
    ProjectExportTest.cpp
    TerminalLauncherTest.cpp
    SolverCases.h
    CfMeshTest.cpp
    FluidDomainTest.cpp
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
    ${CMAKE_SOURCE_DIR}/src/cfdengine/FieldSymbols.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/PhysicsSetup.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/PhysicsSetup.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/PhysicsSetupViews.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/SimulationRunner.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/SimulationRunner.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/SolverLogParser.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/SolverLogParser.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/ResultsView.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/ResultsView.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/Blueprint.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/Blueprint.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/BlueprintInterpreter.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/BlueprintInterpreter.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/CaseLayouts.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/CaseLayouts.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/Command.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/Condition.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/Condition.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/DictBuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/DictBuilder.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/DictTemplate.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/DictTemplate.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/EffectiveCase.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/EffectiveCase.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/FieldWriter.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/FieldWriter.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ForkAdapter.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ForkAdapter.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ICaseLayout.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/InitializationWriter.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/InitializationWriter.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/IPhysicsModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ISolver.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/Issue.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/JsonSchema.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/JsonSchema.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ModuleContext.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ModuleContext.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ModuleFactory.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/ModuleFactory.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/Selector.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/Selector.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverBase.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverBase.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverDefinition.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverDefinition.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverFamilies.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverFamilies.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverRegistry.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/SolverRegistry.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/StepPipeline.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/StepPipeline.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/NumericsOverrides.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/NumericsOverrides.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/history/Snapshot.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/history/Snapshot.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/history/Operation.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/history/Operation.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/history/Operations.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/history/Operations.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/history/History.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/history/History.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/history/ProjectExport.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/history/ProjectExport.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/history/ZipArchive.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/history/ZipArchive.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/RyujinBanner.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/Catalog.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/Catalog.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/CompressibleFlowModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/DriftFluxModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/EnergyModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/GravityModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/GravityModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/IncompressibleFlowModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/IncompressibleFlowModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/MultiphaseEulerModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/RheologyModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/RheologyModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/SolidEnergyModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/TurbulenceModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/TurbulenceModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/VoFModule.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/modules/VoFModule.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/scope/CaseSetup.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/scope/CaseSetup.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/scope/ScopePath.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/scope/ScopeTree.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/scope/ScopeTree.h
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/scope/ValueStore.cpp
    ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/scope/ValueStore.h
    ${CMAKE_SOURCE_DIR}/src/ProjectManager.h
    ${CMAKE_SOURCE_DIR}/src/ProjectManager.cpp
    ${CMAKE_SOURCE_DIR}/src/TerminalLauncher.cpp
    ${CMAKE_SOURCE_DIR}/src/TerminalLauncher.h
    ${CMAKE_SOURCE_DIR}/src/Logger.h
    ${CMAKE_SOURCE_DIR}/src/Logger.cpp
)

target_include_directories(ryujinTests PRIVATE ${CMAKE_SOURCE_DIR}/src)

qt_add_resources(ryujinTests "solvers"
    PREFIX "/ryujin/solvers"
    BASE ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers
    FILES
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/solvers.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/solvers.schema.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/addons.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/addons.schema.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/bcPresets.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/bcPresets.schema.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/bcTypes.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/bcTypes.schema.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/common.schema.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/fields.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/fields.schema.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/materials.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/materials.schema.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/numerics.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/numerics.schema.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/modules.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/modules.schema.json
        ${CMAKE_SOURCE_DIR}/src/cfdengine/solvers/catalog/selectors.schema.json
)
# The schema is checked against the registry in the tests, from the source tree
target_compile_definitions(ryujinTests PRIVATE
    RYUJIN_SOLVERS_DIR="${CMAKE_SOURCE_DIR}/src/cfdengine/solvers"
    RYUJIN_TEST_LOGS_DIR="${CMAKE_SOURCE_DIR}/tests/logs")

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
