import QtQuick
import QtQuick.Layouts
import "."

// A line of the welcome screen's sidebar
Rectangle {
    id: root

    required property string label
    property string shortcut: ""
    property bool selected: false
    property bool available: true
    signal clicked()

    Layout.fillWidth: true
    implicitHeight: 34
    radius: 6
    color: selected ? Style.sidebarSelected : hover.hovered && available ? Style.sidebarHover : "transparent"

    HoverHandler { id: hover; cursorShape: root.available ? Qt.PointingHandCursor : Qt.ArrowCursor }
    TapHandler { enabled: root.available; onTapped: root.clicked() }

    Text {
        anchors.left: parent.left
        anchors.leftMargin: 11
        anchors.verticalCenter: parent.verticalCenter
        text: root.label
        font.pixelSize: 13
        font.bold: root.selected
        color: root.available ? "#ffffff" : Style.sidebarMuted
    }
    Text {
        anchors.right: parent.right
        anchors.rightMargin: 11
        anchors.verticalCenter: parent.verticalCenter
        text: root.shortcut
        font.family: "monospace"
        font.pixelSize: 10
        color: root.available ? "#dfe8f3" : Style.sidebarMuted
    }
}
