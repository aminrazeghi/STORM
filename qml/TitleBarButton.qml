import QtQuick
import QtQuick.Controls
import "."

ToolButton {
    id: root

    property string tip: ""
    property bool closes: false

    implicitWidth: 30
    implicitHeight: 26
    padding: 0
    display: AbstractButton.IconOnly
    icon.width: 16
    icon.height: 16
    icon.color: closes && hovered ? "#ffffff" : Style.white
    ToolTip.text: tip
    ToolTip.visible: hovered && tip !== ""
    ToolTip.delay: 500
    background: Rectangle {
        radius: root.closes ? 0 : 4
        color: !root.hovered ? "transparent" : root.closes ? "#c94a4a" : Style.hoverColor
    }
}
