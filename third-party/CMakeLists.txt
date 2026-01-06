# Third-party QQuickVtkItem library
# Source: https://github.com/john-stone-ics/QML-VTK-Examples

add_library(qquickvtkitem STATIC
    QQuickVtkItem.h
    QQuickVtkItem.cpp
)

target_link_libraries(qquickvtkitem
    PUBLIC Qt6::Quick
    PUBLIC ${VTK_LIBRARIES}
)

target_include_directories(qquickvtkitem
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
)

# Apply VTK autoinit to the library
vtk_module_autoinit(
    TARGETS qquickvtkitem
    MODULES ${VTK_LIBRARIES}
)
