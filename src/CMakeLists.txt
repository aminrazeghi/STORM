# Application source files

set(APP_SOURCES
    main.cpp
    Application.h
    Application.cpp
    VtkViewport.h
    VtkViewport.cpp
    ShellRunner.h
    ShellRunner.cpp
    ConfigManager.h
    ConfigManager.cpp
    CurrentProject.h
    CurrentProject.cpp
    ProjectViewItemModel.h
    ProjectViewItemModel.cpp
    ReadSTL.h
    ReadSTL.cpp
    ProjectManager.h
    ProjectManager.cpp
)

# Make sources available to parent scope
set(APP_SOURCES ${APP_SOURCES} PARENT_SCOPE)
