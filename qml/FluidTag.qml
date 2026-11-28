import QtQuick
import QtQuick.Controls
import "."

// A small coloured word on a row: "open", "through", "leak", "invalid"
Rectangle {
    id: root

    property string text: ""
    property color tint: Style.warningColor

    implicitWidth: label.implicitWidth + 8
    implicitHeight: 15
    radius: 3
    color: Qt.rgba(tint.r, tint.g, tint.b, 0.2)
    border.color: tint
    Label {
        id: label
        anchors.centerIn: parent
        text: root.text
        color: root.tint
        font.pixelSize: 9
    }
}
