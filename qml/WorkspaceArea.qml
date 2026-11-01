import QtQuick
import QtQuick.Controls
import Ryujin 1.0
import "."

Rectangle {
    id: root
    property alias vtkViewport: vtkView
    property bool locationKeysEnabled: false
    SplitView.fillWidth: true
    color: Style.backgroundColor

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
        onHomeClicked: vtkView.setCameraView("front")
    }

    // Transparent overlay — Item itself passes events through to VTK;
    // only the Button children consume their own click area.
    Item {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        anchors.horizontalCenter: parent.horizontalCenter
        width: overlayRow.width + 16
        height: 44

        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(0, 0, 0, 0.45)
            radius: 8
        }

        Row {
            id: overlayRow
            anchors.centerIn: parent
            spacing: 2

            ToolButton {
                id: wireframeButton
                icon.source: "../icons/wireframe.png"
                icon.width: 20
                icon.height: 20
                checked: vtkView.geometryStyle === "wireframe" && vtkView.meshStyle === "wireframe"
                width: 36
                height: 36
                ToolTip.text: "Wireframe"
                ToolTip.visible: hovered
                ToolTip.delay: 500
                onClicked: vtkView.setWireframe(!checked)
                background: Rectangle {
                    radius: 6
                    color: parent.checked
                        ? Qt.rgba(0.51, 0.91, 0.54, 0.35)
                        : (parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent")
                }
            }

            Rectangle {
                width: 1; height: 26
                anchors.verticalCenter: parent.verticalCenter
                color: "#666666"
            }

            ToolButton {
                icon.source: "../icons/view-front.svg"
                icon.width: 20; icon.height: 20
                width: 36; height: 36
                ToolTip.text: "Front View"
                ToolTip.visible: hovered
                ToolTip.delay: 500
                onClicked: vtkView.setCameraView("front")
                background: Rectangle {
                    radius: 6
                    color: parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent"
                }
            }
            ToolButton {
                icon.source: "../icons/view-rear.svg"
                icon.width: 20; icon.height: 20
                width: 36; height: 36
                ToolTip.text: "Back View"
                ToolTip.visible: hovered
                ToolTip.delay: 500
                onClicked: vtkView.setCameraView("back")
                background: Rectangle {
                    radius: 6
                    color: parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent"
                }
            }
            ToolButton {
                icon.source: "../icons/view-left.svg"
                icon.width: 20; icon.height: 20
                width: 36; height: 36
                ToolTip.text: "Left View"
                ToolTip.visible: hovered
                ToolTip.delay: 500
                onClicked: vtkView.setCameraView("left")
                background: Rectangle {
                    radius: 6
                    color: parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent"
                }
            }
            ToolButton {
                icon.source: "../icons/view-right.svg"
                icon.width: 20; icon.height: 20
                width: 36; height: 36
                ToolTip.text: "Right View"
                ToolTip.visible: hovered
                ToolTip.delay: 500
                onClicked: vtkView.setCameraView("right")
                background: Rectangle {
                    radius: 6
                    color: parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent"
                }
            }
            ToolButton {
                icon.source: "../icons/view-top.svg"
                icon.width: 20; icon.height: 20
                width: 36; height: 36
                ToolTip.text: "Top View"
                ToolTip.visible: hovered
                ToolTip.delay: 500
                onClicked: vtkView.setCameraView("top")
                background: Rectangle {
                    radius: 6
                    color: parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent"
                }
            }
            ToolButton {
                icon.source: "../icons/view-bottom.svg"
                icon.width: 20; icon.height: 20
                width: 36; height: 36
                ToolTip.text: "Bottom View"
                ToolTip.visible: hovered
                ToolTip.delay: 500
                onClicked: vtkView.setCameraView("bottom")
                background: Rectangle {
                    radius: 6
                    color: parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent"
                }
            }
        }
    }
}
