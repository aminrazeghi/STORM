cmake_minimum_required(VERSION 3.16)

project(STORM VERSION 0.1 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick)

find_package(VTK 9.3 REQUIRED COMPONENTS
    CommonCore
    CommonColor
    CommonDataModel
    FiltersSources
    InteractionStyle
    InteractionWidgets
    RenderingContextOpenGL2
    RenderingCore
    RenderingFreeType
    RenderingGL2PSOpenGL2
    RenderingOpenGL2
    GUISupportQtQuick
    IOGeometry
)
if(NOT VTK_FOUND)
    message(FATAL_ERROR "VTK 9.3+ is required!")
endif()

qt_standard_project_setup(REQUIRES 6.8)

set(QT_QML_GENERATE_QMLLS_INI ON)

set_source_files_properties(qml/Style.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

enable_testing()
add_subdirectory(tests)


add_subdirectory(third-party)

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
        qml/Main.qml
        qml/TreeItem.qml
        qml/Console.qml
        qml/TopMenuBar.qml
        qml/ProjectPanel.qml
        qml/PropertiesPanel.qml
        qml/WorkspaceArea.qml
        qml/Style.qml
        qml/PreferencesDialog.qml
        qml/AboutDialog.qml
        qml/WelcomeScreen.qml
    SOURCES
        src/VtkViewport.h
        src/VtkViewport.cpp
        src/ReadSTL.h
        src/ReadSTL.cpp
        src/ShellRunner.h
        src/ShellRunner.cpp
        src/ConfigManager.h
        src/ConfigManager.cpp
        src/CurrentProject.h
        src/CurrentProject.cpp
        src/ProjectViewItemModel.h
        src/ProjectViewItemModel.cpp
        src/ProjectManager.h
        src/ProjectManager.cpp
    RESOURCES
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
)

set_target_properties(appSTORM PROPERTIES
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

if(WIN32)
    set_target_properties(appSTORM PROPERTIES
        VS_DEBUGGER_ENVIRONMENT "PATH=%PATH%;${VTK_DIR}/Bin/Debug;${QT_TOP}/bin;${QT_TOP}/plugins/platforms"
        LINK_FLAGS_DEBUG "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
        LINK_FLAGS_RELEASE "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
    )
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT appSTORM)
endif()

target_link_libraries(appSTORM
    PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick
    PRIVATE ${VTK_LIBRARIES}
    PRIVATE pantor::inja
)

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
