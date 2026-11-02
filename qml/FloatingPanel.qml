import QtQuick
import "."

// A panel over the 3D view. Nothing reaches the view through it.
Rectangle {
    color: Style.panelColor
    border.color: Style.handleColor
    radius: 6

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onWheel: function(wheel) { wheel.accepted = true }
    }
}
