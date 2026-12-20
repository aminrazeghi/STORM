import QtQuick
import QtQuick.Controls
import "."

// A choice of one in Preferences, its ring visible on either theme
RadioButton {
    id: root

    property string detail
    implicitHeight: detail !== "" ? 40 : 26
    padding: 0
    spacing: 8
    font.pixelSize: 12
    indicator: Rectangle {
        x: root.leftPadding
        y: 5
        implicitWidth: 16
        implicitHeight: 16
        radius: 8
        opacity: root.enabled ? 1 : 0.5
        color: Style.fieldColor
        border.color: root.checked ? Style.highlightColor : root.hovered ? Style.accentText : Style.mutedText
        border.width: root.checked ? 2 : 1
        Rectangle {
            anchors.centerIn: parent
            width: 8; height: 8; radius: 4
            visible: root.checked
            color: Style.highlightColor
        }
    }
    contentItem: Column {
        leftPadding: root.indicator.width + root.spacing
        opacity: root.enabled ? 1 : 0.5
        spacing: 2
        Text { text: root.text; font: root.font; color: Style.white }
        Text { visible: root.detail !== ""; text: root.detail; font.pixelSize: 11; color: Style.mutedText }
    }
}
