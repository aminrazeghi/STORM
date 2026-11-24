import QtQuick
import QtQuick.Controls
import "."

// An icon in the bottom tray of the 3D view, with a chevron if it opens a menu
ToolButton {
    id: root

    property string tip: ""
    property bool active: false
    property bool chevron: false

    implicitWidth: chevron ? 44 : 34
    implicitHeight: 34
    // Dimmed while it cannot be used
    opacity: enabled ? 1 : 0.35
    padding: 0
    ToolTip.text: tip
    ToolTip.visible: hovered && tip !== "" && !(chevron && active)
    ToolTip.delay: 500
    display: AbstractButton.IconOnly
    icon.width: 18
    icon.height: 18
    icon.color: active ? Style.viewActiveIcon : Style.viewIcon
    leftPadding: chevron ? 5 : 0
    rightPadding: chevron ? 21 : 0
    background: Rectangle {
        radius: 7
        color: root.active ? Style.viewActive : root.hovered ? Style.viewHover : "transparent"
        Text {
            visible: root.chevron
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            text: "⌃"
            font.pixelSize: 12
            color: Style.viewIcon
        }
    }
}
