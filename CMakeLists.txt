cmake_minimum_required(VERSION 3.16)

project(Ryujin VERSION 0.1 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick)

find_package(VTK 9.3 REQUIRED COMPONENTS
    CommonCore
    CommonColor
    CommonDataModel
    FiltersCore
    FiltersFlowPaths
    FiltersGeneral
    FiltersSources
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

add_subdirectory(qml)
add_subdirectory(src)

# The packaging scripts turn this off: tests download GoogleTest and are not shipped
option(RYUJIN_BUILD_TESTS "Build the tests" ON)


add_subdirectory(third-party)
include(cmake/Fluidx.cmake)

if(RYUJIN_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

qt_add_executable(appRyujin
    src/main.cpp
    src/Application.h
    src/Application.cpp
)

target_include_directories(appRyujin PRIVATE ${PROJECT_SOURCE_DIR}/src)

qt_add_qml_module(appRyujin
    URI Ryujin
    VERSION 1.0
    QML_FILES
        ${APP_QML_SOURCES}
    SOURCES
        ${APP_SOURCES}
    RESOURCES
        linux_build/Ryujin.png
        icons/icons/ryujin_icon.svg
        icons/icons/ryujin_emblem.svg
        icons/icons/ryujin_png_icons/ryujin_icon_16.png
        icons/icons/ryujin_png_icons/ryujin_icon_24.png
        icons/icons/ryujin_png_icons/ryujin_icon_32.png
        icons/icons/ryujin_png_icons/ryujin_icon_48.png
        icons/icons/ryujin_png_icons/ryujin_icon_64.png
        icons/icons/ryujin_png_icons/ryujin_icon_128.png
        icons/icons/ryujin_png_icons/ryujin_icon_256.png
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
        icons/view-home.svg
        icons/view-style.svg
        icons/view-solid.svg
        icons/view-shaded.svg
        icons/view-wireframe.svg
        icons/view-display.svg
        icons/view-grid.svg
        icons/view-orthographic.svg
        icons/tool-import.svg
        icons/tool-clean.svg
        icons/tool-inspect.svg
        icons/tool-list.svg
        icons/tool-patch.svg
        icons/tool-domain.svg
        icons/tool-cells.svg
        icons/tool-sides.svg
        icons/tool-extract.svg
        icons/tool-split.svg
        icons/tool-subset.svg
        icons/tool-solver.svg
        icons/tool-fluid.svg
        icons/tool-turbulence.svg
        icons/tool-viscosity.svg
        icons/tool-energy.svg
        icons/tool-gravity.svg
        icons/tool-phases.svg
        icons/tool-regions.svg
        icons/tool-fields.svg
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
        icons/app-help.svg
        icons/app-minimize.svg
        icons/app-maximize.svg
        icons/app-close.svg
        icons/app-new.svg
        icons/app-open.svg
        icons/app-terminal.svg
)

set_target_properties(appRyujin PROPERTIES
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

if(WIN32)
    # The icon in the executable; windows.h must leave min and max alone
    target_sources(appRyujin PRIVATE packaging/windows/ryujin.rc)
    target_compile_definitions(appRyujin PRIVATE NOMINMAX)
    if(MSVC)
        target_compile_options(appRyujin PRIVATE /utf-8)
    endif()
    set_target_properties(appRyujin PROPERTIES
        VS_DEBUGGER_ENVIRONMENT "PATH=%PATH%;${VTK_DIR}/Bin/Debug;${QT_TOP}/bin;${QT_TOP}/plugins/platforms"
        LINK_FLAGS_DEBUG "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
        LINK_FLAGS_RELEASE "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
    )
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT appRyujin)
endif()

# The solver registry and the catalogs, read by SolverRegistry and Catalog
qt_add_resources(appRyujin "solvers"
    PREFIX "/ryujin/solvers"
    BASE src/cfdengine/solvers
    FILES
        src/cfdengine/solvers/solvers.json
        src/cfdengine/solvers/solvers.schema.json
        src/cfdengine/solvers/catalog/addons.json
        src/cfdengine/solvers/catalog/addons.schema.json
        src/cfdengine/solvers/catalog/bcPresets.json
        src/cfdengine/solvers/catalog/bcPresets.schema.json
        src/cfdengine/solvers/catalog/bcTypes.json
        src/cfdengine/solvers/catalog/bcTypes.schema.json
        src/cfdengine/solvers/catalog/common.schema.json
        src/cfdengine/solvers/catalog/fields.json
        src/cfdengine/solvers/catalog/fields.schema.json
        src/cfdengine/solvers/catalog/materials.json
        src/cfdengine/solvers/catalog/numerics.json
        src/cfdengine/solvers/catalog/numerics.schema.json
        src/cfdengine/solvers/catalog/materials.schema.json
        src/cfdengine/solvers/catalog/modules.json
        src/cfdengine/solvers/catalog/modules.schema.json
        src/cfdengine/solvers/catalog/selectors.schema.json
)

target_link_libraries(appRyujin
    PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick
    PRIVATE ${VTK_LIBRARIES}
    PRIVATE pantor::inja
)
if(RYUJIN_HAS_FLUIDX)
    target_link_libraries(appRyujin PRIVATE ryujin_fluidx)
endif()

vtk_module_autoinit(
    TARGETS appRyujin
    MODULES ${VTK_LIBRARIES}
)

include(GNUInstallDirs)
install(TARGETS appRyujin
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
