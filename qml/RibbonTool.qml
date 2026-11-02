import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import "."

ToolButton {
    id: root

    required property string label
    required property url iconSource
    property bool active: false

    implicitWidth: 76
    implicitHeight: 58
    padding: 0
    opacity: enabled ? 1 : 0.4
    contentItem: Column {
        spacing: 5
        topPadding: 8
        IconImage {
            anchors.horizontalCenter: parent.horizontalCenter
            sourceSize: Qt.size(22, 22)
            source: root.iconSource
            color: root.active ? Style.accentText : Style.highlightColor
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.label
            color: Style.white
            font.pixelSize: 10
        }
    }
    background: Rectangle {
        radius: 4
        color: root.hovered ? Style.hoverColor : root.active ? Style.accentBackground : "transparent"
    }
}
