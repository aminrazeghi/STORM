import QtQuick
import QtQuick.Controls
import "."

// A theme in Preferences' Appearance: a small picture of its colours, its name, and a tick
// while it is the one in use
Rectangle {
    id: root

    required property var theme
    property bool selected: false
    signal chosen()

    width: 180
    height: 112
    radius: 8
    color: theme.swatches[0]
    border.color: selected ? Style.highlightColor : Style.handleColor
    border.width: selected ? 2 : 1

    // The window in miniature: a title bar, a panel, and the accent
    Rectangle {
        x: 10; y: 10
        width: parent.width - 20; height: 56
        radius: 4
        color: root.theme.swatches[1]
        border.color: Qt.rgba(0, 0, 0, 0.15)
        Rectangle { width: parent.width; height: 9; radius: 4; color: root.theme.swatches[0]; opacity: 0.8 }
        Rectangle { x: 8; y: 17; width: 46; height: 6; radius: 3; color: root.theme.swatches[3]; opacity: 0.7 }
        Rectangle { x: 8; y: 29; width: 64; height: 6; radius: 3; color: root.theme.swatches[3]; opacity: 0.35 }
        Rectangle { anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 7; width: 36; height: 12; radius: 3; color: root.theme.swatches[2] }
    }
    Row {
        x: 12
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        spacing: 6
        Text { text: root.theme.label; color: root.theme.swatches[3]; font.pixelSize: 12; font.bold: true }
        Text { anchors.verticalCenter: parent.verticalCenter; text: root.theme.dark ? qsTr("dark") : qsTr("light"); color: root.theme.swatches[3]; opacity: 0.6; font.pixelSize: 10 }
    }
    Rectangle {
        visible: root.selected
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 10
        width: 18; height: 18; radius: 9
        color: Style.highlightColor
        Text { anchors.centerIn: parent; text: "✓"; color: "#ffffff"; font.pixelSize: 11; font.bold: true }
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        color: hover.hovered && !root.selected ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
    }
    TapHandler { onTapped: root.chosen() }
}
