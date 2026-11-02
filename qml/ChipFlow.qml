import QtQuick
import QtQuick.Layouts
import "."

// Short words as small rounded labels, wrapping onto more lines
Flow {
    id: root

    property var items: []
    property bool accent: false

    Layout.fillWidth: true
    spacing: 4

    Repeater {
        model: root.items
        Rectangle {
            required property string modelData
            implicitWidth: chipText.implicitWidth + 12
            implicitHeight: 18
            radius: 9
            color: root.accent ? Style.accentBackground : Style.panelAltColor
            border.color: root.accent ? "transparent" : Style.handleColor
            Text {
                id: chipText
                anchors.centerIn: parent
                text: parent.modelData
                font.pixelSize: 10
                color: root.accent ? Style.accentText : Style.textColor
            }
        }
    }
}
