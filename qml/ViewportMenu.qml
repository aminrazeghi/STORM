import QtQuick
import QtQuick.Controls
import AppConfig
import History
import MeshWorkflow
import "."

// The viewport's right-click menu: the selection, the camera, what to show and how, and undo
ViewMenu {
    id: root

    required property var viewport
    signal createPatchRequested()
    signal undoRequested()

    readonly property bool hasSelection: root.viewport.selectedParts.length > 0
    readonly property bool hasObjects: hasSelection || root.viewport.selectedObjects.length > 0

    ViewMenuItem {
        text: qsTr("Create Patch…")
        iconSource: "../icons/tool-patch.svg"
        hint: "Ctrl+P"
        enabled: root.hasSelection
        onTriggered: root.createPatchRequested()
    }
    ViewMenuItem {
        text: qsTr("Remove Selection")
        iconSource: "../icons/select-clear.svg"
        enabled: root.hasObjects
        onTriggered: {
            root.viewport.clearPartSelection()
            root.viewport.clearObjectSelection()
        }
    }
    ViewMenuItem {
        text: qsTr("Focus Selection")
        iconSource: "../icons/view-focus.svg"
        hint: "F"
        enabled: root.hasObjects
        onTriggered: root.viewport.focusObjects([])
    }
    ViewMenuItem {
        text: root.viewport.isolatedObjects.length > 0 ? qsTr("End Isolation") : qsTr("Isolate Selection")
        iconSource: "../icons/view-isolate.svg"
        hint: root.viewport.isolatedObjects.length > 0 ? "Shift+H" : "H"
        enabled: root.hasObjects || root.viewport.isolatedObjects.length > 0
        onTriggered: root.viewport.isolatedObjects.length > 0 ? root.viewport.endIsolation() : root.viewport.isolateObjects([])
    }
    ViewMenuItem {
        text: qsTr("X-ray")
        iconSource: "../icons/view-xray.svg"
        hint: "X"
        checked: root.viewport.xray
        onTriggered: root.viewport.setXray(!root.viewport.xray)
    }
    ViewMenuSeparator {}

    // What a left drag does, as the tray's first buttons
    ViewMenuItem {
        text: qsTr("Pan")
        iconSource: "../icons/view-pan.svg"
        checked: root.viewport.mouseMode === "pan"
        onTriggered: root.viewport.setMouseMode("pan")
    }
    ViewMenuItem {
        text: qsTr("Zoom")
        iconSource: "../icons/view-zoom.svg"
        checked: root.viewport.mouseMode === "zoom"
        onTriggered: root.viewport.setMouseMode("zoom")
    }
    ViewMenuItem {
        text: qsTr("Orbit")
        iconSource: "../icons/view-rotate.svg"
        checked: root.viewport.mouseMode === "rotate"
        onTriggered: root.viewport.setMouseMode("rotate")
    }
    ViewMenuItem {
        text: qsTr("Fit")
        iconSource: "../icons/view-fit.svg"
        onTriggered: root.viewport.fitView()
    }
    ViewMenuItem {
        text: qsTr("Home View")
        iconSource: "../icons/view-home.svg"
        onTriggered: root.viewport.setCameraView("home")
    }
    ViewMenuSeparator {}

    ViewMenu {
        title: qsTr("Geometry")
        icon.source: "../icons/view-solid.svg"
        ViewMenuItem {
            text: qsTr("Show")
            checkable: true
            checked: root.viewport.geometryVisible
            onTriggered: root.viewport.setGeometryVisible(checked)
        }
        ViewMenuSeparator {}
        ViewMenuItem {
            text: qsTr("Solid")
            iconSource: "../icons/view-solid.svg"
            checked: root.viewport.geometryStyle === "solid"
            onTriggered: root.viewport.setGeometryStyle("solid")
        }
        ViewMenuItem {
            text: qsTr("Shaded Solid")
            iconSource: "../icons/view-shaded.svg"
            checked: root.viewport.geometryStyle === "shaded"
            onTriggered: root.viewport.setGeometryStyle("shaded")
        }
        ViewMenuItem {
            text: qsTr("Wireframe")
            iconSource: "../icons/view-wireframe.svg"
            checked: root.viewport.geometryStyle === "wireframe"
            onTriggered: root.viewport.setGeometryStyle("wireframe")
        }
        ViewMenuItem {
            text: qsTr("See-through")
            iconSource: "../icons/view-transparent.svg"
            checked: root.viewport.geometryStyle === "transparent"
            onTriggered: root.viewport.setGeometryStyle("transparent")
        }
    }

    ViewMenu {
        id: meshMenu
        title: qsTr("Mesh")
        icon.source: "../icons/tool-cells.svg"
        enabled: MeshWorkflow.meshViews.length > 0
        ViewMenuItem {
            text: qsTr("Show")
            checkable: true
            checked: root.viewport.meshVisible
            onTriggered: root.viewport.setMeshVisible(checked)
        }
        ViewMenuSeparator {}
        // The meshes on offer go here, after the two items above
        Instantiator {
            model: MeshWorkflow.meshViews
            delegate: ViewMenuItem {
                required property var modelData
                text: modelData.label
                checked: MeshWorkflow.shownMeshView === modelData.id
                onTriggered: MeshWorkflow.showMeshView(modelData.id)
            }
            onObjectAdded: function(index, object) { meshMenu.insertItem(2 + index, object) }
            onObjectRemoved: function(index, object) { meshMenu.removeItem(object) }
        }
        ViewMenuSeparator {}
        ViewMenuItem {
            text: qsTr("Solid")
            iconSource: "../icons/view-solid.svg"
            checked: root.viewport.meshStyle === "solid"
            onTriggered: root.viewport.setMeshStyle("solid")
        }
        ViewMenuItem {
            text: qsTr("Shaded Solid")
            iconSource: "../icons/view-shaded.svg"
            checked: root.viewport.meshStyle === "shaded"
            onTriggered: root.viewport.setMeshStyle("shaded")
        }
        ViewMenuItem {
            text: qsTr("Wireframe")
            iconSource: "../icons/view-wireframe.svg"
            checked: root.viewport.meshStyle === "wireframe"
            onTriggered: root.viewport.setMeshStyle("wireframe")
        }
        ViewMenuItem {
            text: qsTr("See-through")
            iconSource: "../icons/view-transparent.svg"
            checked: root.viewport.meshStyle === "transparent"
            onTriggered: root.viewport.setMeshStyle("transparent")
        }
    }

    ViewMenu {
        title: qsTr("View From")
        icon.source: "../icons/view-perspective.svg"
        ViewMenuItem { text: qsTr("Top"); iconSource: "../icons/view-top.svg"; onTriggered: root.viewport.setCameraView("top") }
        ViewMenuItem { text: qsTr("Bottom"); iconSource: "../icons/view-bottom.svg"; onTriggered: root.viewport.setCameraView("bottom") }
        ViewMenuItem { text: qsTr("Front"); iconSource: "../icons/view-front.svg"; onTriggered: root.viewport.setCameraView("front") }
        ViewMenuItem { text: qsTr("Back"); iconSource: "../icons/view-rear.svg"; onTriggered: root.viewport.setCameraView("back") }
        ViewMenuItem { text: qsTr("Left"); iconSource: "../icons/view-left.svg"; onTriggered: root.viewport.setCameraView("left") }
        ViewMenuItem { text: qsTr("Right"); iconSource: "../icons/view-right.svg"; onTriggered: root.viewport.setCameraView("right") }
    }
    ViewMenuSeparator {}

    ViewMenuItem {
        text: History.canUndo ? qsTr("Undo %1").arg(History.undoLabel) : qsTr("Undo")
        iconSource: "../icons/app-undo.svg"
        hint: "Ctrl+Z"
        enabled: ProjectManager.hasProject && History.canUndo
        onTriggered: root.undoRequested()
    }
}
