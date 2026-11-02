import QtQuick
import QtQuick.Controls
import "."

// The box stays visible on a dark panel, ticked or not
CheckBox {
    id: root

    implicitHeight: 24
    spacing: 6
    padding: 0
    font.pixelSize: 11
    indicator: Rectangle {
        x: root.leftPadding
        anchors.verticalCenter: parent.verticalCenter
        implicitWidth: 16
        implicitHeight: 16
        radius: 3
        opacity: root.enabled ? 1 : 0.5
        color: root.checked ? Style.highlightColor : Style.fieldColor
        border.color: root.checked ? Style.highlightColor : root.hovered ? Style.accentText : Style.mutedText
        Text {
            anchors.centerIn: parent
            visible: root.checked
            text: "✓"
            color: "#ffffff"
            font.pixelSize: 11
            font.bold: true
        }
    }
    contentItem: Text {
        text: root.text
        font: root.font
        color: Style.white
        leftPadding: root.indicator.width + root.spacing
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
