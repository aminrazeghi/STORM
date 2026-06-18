cmake_minimum_required(VERSION 3.16)

project(STORM VERSION 0.1 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Quick)

# VTK setup
find_package(VTK)

if (NOT VTK_FOUND OR VTK_VERSION VERSION_LESS "9.0.0")
  message("Skipping ${CFDGUIAPP}: ${VTK_NOT_FOUND_MESSAGE}")
  message("VTK>9.3 is required!")
  return ()
endif()

qt_standard_project_setup(REQUIRES 6.8)


set(QT_QML_GENERATE_QMLLS_INI ON) # everytime qt6_add_qml_module is called `.qmlls.ini` will be generated too.

# Add subdirectories
add_subdirectory(third-party)
add_subdirectory(src)

# Tests
enable_testing()
add_subdirectory(tests)

# Prefix source files with src/ directory
list(TRANSFORM APP_SOURCES PREPEND "src/")

qt_add_executable(appSTORM
    ${APP_SOURCES}
)

qt_add_qml_module(appSTORM
    URI STORM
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
    RESOURCES
        qml/qmldir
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

# Qt for iOS sets MACOSX_BUNDLE_GUI_IDENTIFIER automatically since Qt 6.1.
# If you are developing for iOS or macOS you should consider setting an
# explicit, fixed bundle identifier manually though.
set_target_properties(appSTORM PROPERTIES
#    MACOSX_BUNDLE_GUI_IDENTIFIER com.example.appSTORM
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

target_link_libraries(appSTORM
    PRIVATE Qt6::Quick
    PRIVATE qquickvtkitem
)

if(WIN32)
    set_target_properties(appSTORM PROPERTIES
      VS_DEBUGGER_ENVIRONMENT "PATH=%PATH%;${VTK_DIR}/Bin/Debug;${QT_TOP}/bin;${QT_TOP}/plugins/platforms"
    )
    set_target_properties(appSTORM PROPERTIES
      LINK_FLAGS_DEBUG "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
      LINK_FLAGS_RELEASE "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
    )
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY
      VS_STARTUP_PROJECT appSTORM
    )
endif()

include(GNUInstallDirs)
install(TARGETS appSTORM
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
