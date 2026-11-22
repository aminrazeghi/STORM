import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import "."

// Shows or hides something from the project tree: an open eye while it shows, a crossed
// one while hidden
ToolButton {
    id: root

    property bool shown: true
    // What it shows or hides, for the tooltip: "Show the graphs"
    property string what: ""
    signal switched(bool shown)

    implicitWidth: 22
    implicitHeight: 22
    padding: 3
    onClicked: root.switched(!root.shown)
    ToolTip.text: (root.shown ? qsTr("Hide") : qsTr("Show")) + (root.what !== "" ? " " + root.what : "")
    ToolTip.visible: hovered
    ToolTip.delay: 400
    // Two icons, one shown at a time, rather than one whose source and colour change:
    // an IconImage changing both at once left its old texture in the scene after Qt had
    // freed it, which crashed with NVIDIA's OpenGL when a mesh hid or showed an STL
    contentItem: Item {
        IconImage {
            anchors.fill: parent
            visible: root.shown
            sourceSize: Qt.size(16, 16)
            source: "../icons/view-eye.svg"
            color: Style.textColor
        }
        IconImage {
            anchors.fill: parent
            visible: !root.shown
            sourceSize: Qt.size(16, 16)
            source: "../icons/view-eye-off.svg"
            color: Style.mutedText
        }
    }
    background: Rectangle { radius: 4; color: root.hovered ? Style.hoverColor : "transparent" }
}
