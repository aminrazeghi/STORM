import QtQuick
import QtQuick.Controls
import MeshWorkflow
import "."

// The viewport's right-click menu: what to show, how to draw it, and from where
Menu {
    id: root

    required property var viewport
    signal createPatchRequested()

    palette.window: Style.panelColor
    palette.base: Style.panelColor
    palette.button: Style.panelColor
    palette.text: Style.textColor
    palette.windowText: Style.textColor
    palette.buttonText: Style.textColor
    palette.highlight: Style.highlightColor
    palette.highlightedText: "#ffffff"
    palette.mid: Style.headerColor

    ShortcutMenuItem {
        text: qsTr("Create Patch…")
        hint: "Ctrl+P"
        enabled: root.viewport.selectedParts.length > 0
        onTriggered: root.createPatchRequested()
    }
    MenuItem {
        text: qsTr("Clear Selection")
        enabled: root.viewport.selectedParts.length > 0
        onTriggered: root.viewport.clearPartSelection()
    }
    MenuSeparator {}

    Menu {
        title: qsTr("Geometry")
        palette: root.palette
        MenuItem {
            text: qsTr("Show")
            checkable: true
            checked: root.viewport.geometryVisible
            onTriggered: root.viewport.setGeometryVisible(checked)
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Solid")
            checkable: true
            checked: root.viewport.geometryStyle === "solid"
            onTriggered: root.viewport.setGeometryStyle("solid")
        }
        MenuItem {
            text: qsTr("Shaded Solid")
            checkable: true
            checked: root.viewport.geometryStyle === "shaded"
            onTriggered: root.viewport.setGeometryStyle("shaded")
        }
        MenuItem {
            text: qsTr("Wireframe")
            checkable: true
            checked: root.viewport.geometryStyle === "wireframe"
            onTriggered: root.viewport.setGeometryStyle("wireframe")
        }
    }

    Menu {
        id: meshMenu
        title: qsTr("Mesh")
        palette: root.palette
        enabled: MeshWorkflow.meshViews.length > 0
        MenuItem {
            text: qsTr("Show")
            checkable: true
            checked: root.viewport.meshVisible
            onTriggered: root.viewport.setMeshVisible(checked)
        }
        MenuSeparator {}
        // The meshes on offer go here, after the two items above
        Instantiator {
            model: MeshWorkflow.meshViews
            delegate: MenuItem {
                required property var modelData
                text: modelData.label
                checkable: true
                checked: MeshWorkflow.shownMeshView === modelData.id
                onTriggered: MeshWorkflow.showMeshView(modelData.id)
            }
            onObjectAdded: function(index, object) { meshMenu.insertItem(2 + index, object) }
            onObjectRemoved: function(index, object) { meshMenu.removeItem(object) }
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Solid")
            checkable: true
            checked: root.viewport.meshStyle === "solid"
            onTriggered: root.viewport.setMeshStyle("solid")
        }
        MenuItem {
            text: qsTr("Shaded Solid")
            checkable: true
            checked: root.viewport.meshStyle === "shaded"
            onTriggered: root.viewport.setMeshStyle("shaded")
        }
        MenuItem {
            text: qsTr("Wireframe")
            checkable: true
            checked: root.viewport.meshStyle === "wireframe"
            onTriggered: root.viewport.setMeshStyle("wireframe")
        }
        MenuItem {
            text: qsTr("See-through")
            checkable: true
            checked: root.viewport.meshStyle === "transparent"
            onTriggered: root.viewport.setMeshStyle("transparent")
        }
    }

    Menu {
        title: qsTr("View")
        palette: root.palette
        MenuItem { text: qsTr("Home"); onTriggered: root.viewport.setCameraView("home") }
        MenuItem { text: qsTr("Top"); onTriggered: root.viewport.setCameraView("top") }
        MenuItem { text: qsTr("Bottom"); onTriggered: root.viewport.setCameraView("bottom") }
        MenuItem { text: qsTr("Front"); onTriggered: root.viewport.setCameraView("front") }
        MenuItem { text: qsTr("Back"); onTriggered: root.viewport.setCameraView("back") }
        MenuItem { text: qsTr("Left"); onTriggered: root.viewport.setCameraView("left") }
        MenuItem { text: qsTr("Right"); onTriggered: root.viewport.setCameraView("right") }
    }
}
