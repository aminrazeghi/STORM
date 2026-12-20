cmake_minimum_required(VERSION 3.16)

project(STORM VERSION 0.1 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick Concurrent Network)

find_package(VTK 9.3 REQUIRED COMPONENTS
    CommonCore
    CommonColor
    CommonDataModel
    FiltersCore
    FiltersFlowPaths
    FiltersGeneral
    FiltersSources
    FiltersVerdict
    InteractionStyle
    InteractionWidgets
    RenderingContextOpenGL2
    RenderingAnnotation
    RenderingCore
    RenderingFreeType
    RenderingGL2PSOpenGL2
    RenderingOpenGL2
    GUISupportQtQuick
    IOGeometry
    IOParallel
)
if(NOT VTK_FOUND)
    message(FATAL_ERROR "VTK 9.3+ is required!")
endif()

qt_standard_project_setup(REQUIRES 6.8)

set(QT_QML_GENERATE_QMLLS_INI ON)

set_source_files_properties(qml/Style.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(qml/PhysicsText.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(qml/ResultsSettings.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

include(cmake/Occt.cmake)
include(cmake/Fluidx.cmake)

# The release version, kept in one place: the About dialog, which a release tag must match
file(STRINGS qml/AboutDialog.qml STORM_VERSION_LINE REGEX "readonly property string version:")
string(REGEX REPLACE ".*version: \"([^\"]*)\".*" "\\1" STORM_VERSION "${STORM_VERSION_LINE}")
if(NOT STORM_VERSION MATCHES "^[0-9]")
    message(FATAL_ERROR "No version found in qml/AboutDialog.qml")
endif()
add_compile_definitions(STORM_VERSION="${STORM_VERSION}")
# The GitHub repository ("owner/name") whose releases are STORM's: the title bar says when
# its latest release is newer than this build (UpdateCheck, UpdateChecker). Change it here,
# or with -DSTORM_GITHUB_REPOSITORY=owner/name.
set(STORM_GITHUB_REPOSITORY "aminrazeghi/STORM" CACHE STRING "GitHub repository (owner/name) whose releases the app checks for updates")
if(NOT STORM_GITHUB_REPOSITORY MATCHES "^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$")
    message(FATAL_ERROR "STORM_GITHUB_REPOSITORY must be owner/name, not \"${STORM_GITHUB_REPOSITORY}\"")
endif()
add_compile_definitions(STORM_GITHUB_REPOSITORY="${STORM_GITHUB_REPOSITORY}")
# Re-read it when the dialog changes
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS qml/AboutDialog.qml)

add_subdirectory(qml)
add_subdirectory(src)

# The packaging scripts turn this off: tests download GoogleTest and are not shipped
option(STORM_BUILD_TESTS "Build the tests" ON)


add_subdirectory(third-party)

if(STORM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

qt_add_executable(appSTORM
    src/main.cpp
    src/Application.h
    src/Application.cpp
)

target_include_directories(appSTORM PRIVATE ${PROJECT_SOURCE_DIR}/src)

qt_add_qml_module(appSTORM
    URI STORM
    VERSION 1.0
    QML_FILES
        ${APP_QML_SOURCES}
    SOURCES
        ${APP_SOURCES}
    RESOURCES
        linux_build/STORM.png
        icons/icons/storm_icon.svg
        icons/icons/storm_emblem.svg
        icons/icons/storm_png_icons/storm_icon_16.png
        icons/icons/storm_png_icons/storm_icon_24.png
        icons/icons/storm_png_icons/storm_icon_32.png
        icons/icons/storm_png_icons/storm_icon_48.png
        icons/icons/storm_png_icons/storm_icon_64.png
        icons/icons/storm_png_icons/storm_icon_128.png
        icons/icons/storm_png_icons/storm_icon_256.png
        icons/setup.png
        icons/gear.png
        icons/tech.png
        icons/material.png
        icons/vectors.png
        icons/view-front.svg
        icons/view-rear.svg
        icons/view-left.svg
        icons/view-right.svg
        icons/view-top.svg
        icons/view-bottom.svg
        icons/view-perspective.svg
        icons/wireframe.png
        icons/patch-refinement.svg
        icons/patch-layers.svg
        icons/view-rotate.svg
        icons/view-pan.svg
        icons/view-zoom.svg
        icons/view-fit.svg
        icons/time-play.svg
        icons/time-record.svg
        icons/time-pause.svg
        icons/time-next.svg
        icons/time-previous.svg
        icons/time-first.svg
        icons/time-last.svg
        icons/time-loop.svg
        icons/view-home.svg
        icons/view-style.svg
        icons/view-solid.svg
        icons/view-shaded.svg
        icons/view-wireframe.svg
        icons/view-transparent.svg
        icons/view-xray.svg
        icons/view-isolate.svg
        icons/view-focus.svg
        icons/view-display.svg
        icons/view-grid.svg
        icons/select-clear.svg
        icons/view-orthographic.svg
        icons/tool-import.svg
        icons/tool-clean.svg
        icons/tool-inspect.svg
        icons/tool-graphs.svg
        icons/view-eye.svg
        icons/view-eye-off.svg
        icons/tool-list.svg
        icons/tool-parameters.svg
        icons/tool-patch.svg
        icons/tool-domain.svg
        icons/tool-cells.svg
        icons/tool-sides.svg
        icons/tool-extract.svg
        icons/tool-split.svg
        icons/tool-plane.svg
        icons/tool-subset.svg
        icons/tool-solver.svg
        icons/tool-fluid.svg
        icons/tool-turbulence.svg
        icons/tool-viscosity.svg
        icons/tool-energy.svg
        icons/tool-heat.svg
        icons/tool-gravity.svg
        icons/tool-phases.svg
        icons/tool-regions.svg
        icons/tool-fields.svg
        icons/tool-legend.svg
        icons/tool-numerics.svg
        icons/tool-generate.svg
        icons/tool-delete.svg
        icons/tool-surface.svg
        icons/tool-features.svg
        icons/tool-location.svg
        icons/tool-box.svg
        icons/tool-fluent.svg
        icons/tool-run.svg
        icons/tool-quality.svg
        icons/app-save.svg
        icons/app-undo.svg
        icons/app-export.svg
        icons/app-settings.svg
        icons/pref-search.svg
        icons/pref-appearance.svg
        icons/pref-graphics.svg
        icons/pref-openfoam.svg
        icons/pref-paraview.svg
        icons/pref-chevron.svg
        icons/project-settings.svg
        icons/app-help.svg
        icons/app-minimize.svg
        icons/app-maximize.svg
        icons/app-close.svg
        icons/app-new.svg
        icons/app-open.svg
        icons/app-terminal.svg
)

set_target_properties(appSTORM PROPERTIES
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

if(WIN32)
    # The icon in the executable; windows.h must leave min and max alone
    target_sources(appSTORM PRIVATE packaging/windows/storm.rc)
    target_compile_definitions(appSTORM PRIVATE NOMINMAX)
    # SystemMemory's GetProcessMemoryInfo
    target_link_libraries(appSTORM PRIVATE psapi)
    if(MSVC)
        target_compile_options(appSTORM PRIVATE /utf-8)
    endif()
    set_target_properties(appSTORM PROPERTIES
        VS_DEBUGGER_ENVIRONMENT "PATH=%PATH%;${VTK_DIR}/Bin/Debug;${QT_TOP}/bin;${QT_TOP}/plugins/platforms"
        LINK_FLAGS_DEBUG "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
        LINK_FLAGS_RELEASE "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
    )
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT appSTORM)
endif()

# The solver registry and the catalogs, read by SolverRegistry and Catalog
qt_add_resources(appSTORM "solvers"
    PREFIX "/storm/solvers"
    BASE ${STORM_SOLVER_DATA_BASE}
    FILES ${STORM_SOLVER_DATA}
)
# The welcome screen's example projects (examples/<id>/), read by ExampleProjects
file(GLOB_RECURSE STORM_EXAMPLE_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/examples/*)
list(FILTER STORM_EXAMPLE_FILES EXCLUDE REGEX "/examples/README\\.md$")
qt_add_resources(appSTORM "examples"
    PREFIX "/storm/examples"
    BASE ${CMAKE_SOURCE_DIR}/examples
    FILES ${STORM_EXAMPLE_FILES}
)

target_link_libraries(appSTORM
    PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Concurrent Qt6::Network
    PRIVATE ${VTK_LIBRARIES}
    PRIVATE pantor::inja
)
if(STORM_HAS_FLUIDX)
    target_link_libraries(appSTORM PRIVATE storm_fluidx storm_fluidx_vtk)
endif()
storm_link_occt(appSTORM)

vtk_module_autoinit(
    TARGETS appSTORM
    MODULES ${VTK_LIBRARIES}
)

include(GNUInstallDirs)
install(TARGETS appSTORM
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
