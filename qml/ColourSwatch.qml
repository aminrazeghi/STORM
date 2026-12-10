import QtQuick
import QtQuick.Controls
import "."

// A colour to click, ringed when it is the one chosen
AbstractButton {
    id: root

    property color colour: "white"
    property bool chosen: false

    implicitWidth: 24
    implicitHeight: 24
    hoverEnabled: true
    background: Rectangle {
        radius: 5
        color: root.colour
        border.width: root.chosen ? 2 : 1
        border.color: root.chosen ? Style.highlightColor : (root.hovered ? Style.textColor : Style.handleColor)
    }
    contentItem: Text {
        text: root.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font.pixelSize: 12
        font.bold: true
        // Readable on any colour
        color: (root.colour.r * 0.3 + root.colour.g * 0.59 + root.colour.b * 0.11) > 0.5 ? "black" : "white"
    }
}
