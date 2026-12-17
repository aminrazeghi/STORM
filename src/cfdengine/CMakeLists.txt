# The CFD engine: OpenFOAM environment and jobs, case files, meshing, physics, running, results.
# Qt Core only, so the tests compile all of it.
add_subdirectory(history)
add_subdirectory(solvers)

# STEP needs OpenCASCADE (cmake/Occt.cmake); without it GeometryConverter refuses STEP
if(STORM_HAS_OCCT)
    list(APPEND STORM_CORE_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/StepToStl.cpp)
endif()

list(APPEND STORM_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/CaseModel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CaseModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CaseWriter.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CaseWriter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CheckMeshReport.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CheckMeshReport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MeshRegionReport.h
    ${CMAKE_CURRENT_SOURCE_DIR}/MeshRegionReport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DictRenderer.h
    ${CMAKE_CURRENT_SOURCE_DIR}/DictRenderer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/FieldSymbols.h
    ${CMAKE_CURRENT_SOURCE_DIR}/AxisLabels.h
    ${CMAKE_CURRENT_SOURCE_DIR}/FluidDomain.h
    ${CMAKE_CURRENT_SOURCE_DIR}/FluidDomain.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CadOrientation.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CadOrientation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/FoamEnvironment.h
    ${CMAKE_CURRENT_SOURCE_DIR}/FoamEnvironment.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/FoamJobRunner.h
    ${CMAKE_CURRENT_SOURCE_DIR}/FoamJobRunner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/GeometryConverter.h
    ${CMAKE_CURRENT_SOURCE_DIR}/GeometryConverter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MeshImport.h
    ${CMAKE_CURRENT_SOURCE_DIR}/MeshImport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MeshParameters.h
    ${CMAKE_CURRENT_SOURCE_DIR}/MeshParameters.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ParameterFile.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ParameterFile.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MeshWorkflow.h
    ${CMAKE_CURRENT_SOURCE_DIR}/MeshWorkflow.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PlaneSplit.h
    ${CMAKE_CURRENT_SOURCE_DIR}/PlaneSplit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MonitorFiles.h
    ${CMAKE_CURRENT_SOURCE_DIR}/MonitorFiles.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MonitorView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/MonitorView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PhysicsSetup.h
    ${CMAKE_CURRENT_SOURCE_DIR}/PhysicsSetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PhysicsSetupViews.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PhysicsSetupParameters.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PlotPalette.h
    ${CMAKE_CURRENT_SOURCE_DIR}/PlotPath.h
    ${CMAKE_CURRENT_SOURCE_DIR}/PlotPath.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ResidualHistory.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ResidualHistory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ResultsView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ResultsView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SeedSource.h
    ${CMAKE_CURRENT_SOURCE_DIR}/SeedSource.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/StormBanner.h
    ${CMAKE_CURRENT_SOURCE_DIR}/SimulationRunner.h
    ${CMAKE_CURRENT_SOURCE_DIR}/SimulationRunner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SolverLogParser.h
    ${CMAKE_CURRENT_SOURCE_DIR}/SolverLogParser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PolyMeshFiles.h
    ${CMAKE_CURRENT_SOURCE_DIR}/PolyMeshFiles.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/WriteSettings.h
    ${CMAKE_CURRENT_SOURCE_DIR}/WriteSettings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/StlFile.h
    ${CMAKE_CURRENT_SOURCE_DIR}/StlFile.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/InitializationSurfaces.h
    ${CMAKE_CURRENT_SOURCE_DIR}/InitializationSurfaces.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/VoFChecks.h
    ${CMAKE_CURRENT_SOURCE_DIR}/VoFChecks.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SurfaceCheckReport.h
    ${CMAKE_CURRENT_SOURCE_DIR}/SurfaceCheckReport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/VtmReader.h
    ${CMAKE_CURRENT_SOURCE_DIR}/VtmReader.cpp
)

set(STORM_CORE_SOURCES ${STORM_CORE_SOURCES} PARENT_SCOPE)
set(STORM_SOLVER_DATA ${STORM_SOLVER_DATA} PARENT_SCOPE)
set(STORM_SOLVER_DATA_BASE ${STORM_SOLVER_DATA_BASE} PARENT_SCOPE)
