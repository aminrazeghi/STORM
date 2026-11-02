import QtQuick
import QtQuick.Controls
import "."

// Blue for what a panel is for, and dark with an outline for the rest
Button {
    id: root

    property bool primary: false

    implicitHeight: 30
    font.pixelSize: 11
    font.bold: primary
    contentItem: Text {
        text: root.text
        font: root.font
        color: root.primary ? "#ffffff" : Style.white
        opacity: root.enabled ? 1 : 0.5
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: 4
        opacity: root.enabled ? 1 : 0.5
        color: root.primary ? (root.down ? Qt.darker(Style.highlightColor, 1.2) : root.hovered ? Qt.lighter(Style.highlightColor, 1.1) : Style.highlightColor)
                            : (root.down || root.hovered ? Style.hoverColor : "transparent")
        border.color: root.primary ? "transparent" : Style.handleColor
    }
}
