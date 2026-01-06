cmake_minimum_required(VERSION 3.16)

project(cfd_first_iteration VERSION 0.1 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Quick)

# VTK setup
find_package(VTK)

if (NOT VTK_FOUND OR VTK_VERSION VERSION_LESS "9.0.0")
  message("Skipping ${CFDGUIAPP}: ${VTK_NOT_FOUND_MESSAGE}")
  return ()
endif()

qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(appcfd_first_iteration
    src/main.cpp
    src/MyVtkItem.h
    src/MyVtkItem.cpp
    src/QQuickVtkItem.h
    src/QQuickVtkItem.cpp
    src/ConfigManager.h
    src/ConfigManager.cpp
    src/CurrentProject.h
    src/CurrentProject.cpp
    src/ProjectViewItemModel.h
    src/ProjectViewItemModel.cpp
)

qt_add_qml_module(appcfd_first_iteration
    URI cfd_first_iteration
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
        qml/WelcomeScreen.qml
    RESOURCES
        qml/qmldir
        icons/setup.png
        icons/gear.png
        icons/tech.png
        icons/material.png
        icons/vectors.png
)

# Qt for iOS sets MACOSX_BUNDLE_GUI_IDENTIFIER automatically since Qt 6.1.
# If you are developing for iOS or macOS you should consider setting an
# explicit, fixed bundle identifier manually though.
set_target_properties(appcfd_first_iteration PROPERTIES
#    MACOSX_BUNDLE_GUI_IDENTIFIER com.example.appcfd_first_iteration
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

target_link_libraries(appcfd_first_iteration
    PRIVATE Qt6::Quick
    ${VTK_LIBRARIES}
)

vtk_module_autoinit( TARGETS appcfd_first_iteration MODULES ${VTK_LIBRARIES} )

if(WIN32)
    set_target_properties(appcfd_first_iteration PROPERTIES
      VS_DEBUGGER_ENVIRONMENT "PATH=%PATH%;${VTK_DIR}/Bin/Debug;${QT_TOP}/bin;${QT_TOP}/plugins/platforms"
    )
    set_target_properties(appcfd_first_iteration PROPERTIES
      LINK_FLAGS_DEBUG "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
      LINK_FLAGS_RELEASE "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
    )
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY
      VS_STARTUP_PROJECT appcfd_first_iteration
    )
endif()

include(GNUInstallDirs)
install(TARGETS appcfd_first_iteration
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
