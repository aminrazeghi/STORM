# Sources of the app's QML module, gathered from each subdirectory's CMakeLists.txt.
# main.cpp and Application are in the root CMakeLists.txt's qt_add_executable.
#
#   STORM_CORE_SOURCES   Qt Core only; the tests compile these too
#   STORM_GUI_SOURCES    VTK and Qt Quick; the app only
#   APP_SOURCES           both, for qt_add_qml_module
#   STORM_SOLVER_DATA    solvers.json and the catalogs, bundled under :/storm/solvers
#                         relative to STORM_SOLVER_DATA_BASE
add_subdirectory(cfdengine)

list(APPEND STORM_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/AnimationFrames.h
    ${CMAKE_CURRENT_SOURCE_DIR}/AnimationFrames.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CommandLine.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CommandLine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ConfigManager.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ConfigManager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ExampleProjects.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ExampleProjects.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/FileAssociation.h
    ${CMAKE_CURRENT_SOURCE_DIR}/FileAssociation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Logger.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Logger.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ProjectManager.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ProjectManager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ReadCounter.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ReadCounter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SceneObjects.h
    ${CMAKE_CURRENT_SOURCE_DIR}/SceneObjects.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ConsoleLines.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ConsoleLines.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ShellRunner.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ShellRunner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SystemMemory.h
    ${CMAKE_CURRENT_SOURCE_DIR}/SystemMemory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/TerminalLauncher.h
    ${CMAKE_CURRENT_SOURCE_DIR}/TerminalLauncher.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/UpdateCheck.h
    ${CMAKE_CURRENT_SOURCE_DIR}/UpdateCheck.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/AppImageUpdate.h
    ${CMAKE_CURRENT_SOURCE_DIR}/AppImageUpdate.cpp
    # Qt Network as well, which the tests link for it
    ${CMAKE_CURRENT_SOURCE_DIR}/InstallerUpdate.h
    ${CMAKE_CURRENT_SOURCE_DIR}/InstallerUpdate.cpp
)

set(STORM_GUI_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/AnimationExport.h
    ${CMAKE_CURRENT_SOURCE_DIR}/AnimationExport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MeshSlice.h
    ${CMAKE_CURRENT_SOURCE_DIR}/MeshSlice.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CadModel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CadModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CadScene.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CadView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CadView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/FluidDomainController.h
    ${CMAKE_CURRENT_SOURCE_DIR}/FluidDomainController.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SplitPlaneController.h
    ${CMAKE_CURRENT_SOURCE_DIR}/SplitPlaneController.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CurrentProject.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CurrentProject.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ProjectViewItemModel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ProjectViewItemModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ReadSTL.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ReadSTL.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MonitorPlot.h
    ${CMAKE_CURRENT_SOURCE_DIR}/MonitorPlot.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ResidualPlot.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ResidualPlot.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/VtkResults.h
    ${CMAKE_CURRENT_SOURCE_DIR}/VtkResults.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/VtkViewport.h
    ${CMAKE_CURRENT_SOURCE_DIR}/VtkViewport.cpp
    # Qt Network: the app only
    ${CMAKE_CURRENT_SOURCE_DIR}/UpdateChecker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/UpdateChecker.cpp
)

set(STORM_CORE_SOURCES ${STORM_CORE_SOURCES} PARENT_SCOPE)
set(STORM_GUI_SOURCES ${STORM_GUI_SOURCES} PARENT_SCOPE)
set(APP_SOURCES ${STORM_CORE_SOURCES} ${STORM_GUI_SOURCES} PARENT_SCOPE)
set(STORM_SOLVER_DATA ${STORM_SOLVER_DATA} PARENT_SCOPE)
set(STORM_SOLVER_DATA_BASE ${STORM_SOLVER_DATA_BASE} PARENT_SCOPE)
