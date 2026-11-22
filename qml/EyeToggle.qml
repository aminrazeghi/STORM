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
    contentItem: IconImage {
        sourceSize: Qt.size(16, 16)
        source: root.shown ? "../icons/view-eye.svg" : "../icons/view-eye-off.svg"
        color: root.shown ? Style.textColor : Style.mutedText
    }
    background: Rectangle { radius: 4; color: root.hovered ? Style.hoverColor : "transparent" }
}
