import QtQuick
import QtQuick.Layouts
import "."

// An OpenFOAM installation found on this computer, in Preferences' OpenFOAM page: its
// name, kind, and folder, marked while it is the one in use; a click uses it
Rectangle {
    id: root

    property string title
    property string kind
    property string location
    property bool active: false
    signal chosen()

    Layout.fillWidth: true
    implicitHeight: 52
    radius: 6
    color: active ? Style.accentBackground : hover.hovered ? Style.hoverColor : Style.panelColor
    border.color: active ? Style.highlightColor : Style.handleColor

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        spacing: 12
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text { text: root.title; color: root.active ? Style.accentText : Style.white; font.pixelSize: 12; font.bold: root.active }
            Text { Layout.fillWidth: true; text: root.kind + " · " + root.location; color: Style.mutedText; font.pixelSize: 11; elide: Text.ElideMiddle }
        }
        Text { visible: root.active; text: qsTr("In use"); color: Style.accentText; font.pixelSize: 11 }
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.chosen() }
}
