import QtQuick
import QtQuick.Controls
import Ryujin 1.0
import "."

Rectangle {
    id: root
    property alias vtkViewport: vtkView
    property bool locationKeysEnabled: false
    SplitView.fillWidth: true
    color: "#2d3340"

    VtkViewport {
        id: vtkView
        anchors.fill: parent

        // Passive, so VTK still gets a right drag, which zooms
        TapHandler {
            acceptedButtons: Qt.RightButton
            gesturePolicy: TapHandler.DragThreshold
            onTapped: function(eventPoint) {
                viewportMenu.popup(vtkView, eventPoint.position.x, eventPoint.position.y)
            }
        }

        // Takes focus from a number field, whose arrow keys move its cursor
        TapHandler {
            acceptedButtons: Qt.LeftButton
            gesturePolicy: TapHandler.DragThreshold
            onPressedChanged: if (pressed) focusHolder.forceActiveFocus()
        }

        ViewportMenu {
            id: viewportMenu
            viewport: vtkView
            onCreatePatchRequested: patchDialog.start()
        }

        LocationKeys {
            viewport: vtkView
            enabled: root.locationKeysEnabled && !viewportMenu.visible
        }
    }

    StlPatchDialog {
        id: patchDialog
        viewport: vtkView
    }

    Shortcut {
        sequence: "Ctrl+P"
        enabled: vtkView.selectedParts.length > 0 && !patchDialog.visible
        onActivated: patchDialog.start()
    }

    function createPatch() { patchDialog.start() }
    function renamePatch(patch) { patchDialog.startRename(patch) }

    // Beside the viewport, not in it: it takes every key that reaches it, shortcuts
    // included
    Item { id: focusHolder }

    ViewGizmo {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 12
        viewDirection: vtkView.viewDirection
        viewUp: vtkView.viewUp
        onAxisClicked: function(axis) { vtkView.viewFrom(axis) }
        onHomeClicked: vtkView.setCameraView("home")
    }

    ViewportTray {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        anchors.horizontalCenter: parent.horizontalCenter
        viewport: vtkView
    }
}
