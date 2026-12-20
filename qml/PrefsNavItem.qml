import QtQuick
import QtQuick.Controls.impl
import QtQuick.Layouts
import "."

// A page in Preferences' sidebar: its icon and name, filled while it shows, and dimmed
// while a search finds nothing on it
Rectangle {
    id: root

    property string label
    property string iconSource
    property bool selected: false
    property bool matches: true
    signal clicked()

    implicitHeight: 36
    radius: 6
    color: selected ? Style.accentBackground : hover.hovered ? Style.hoverColor : "transparent"
    opacity: matches ? 1 : 0.4

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 10
        spacing: 10
        IconImage {
            sourceSize: Qt.size(18, 18)
            source: root.iconSource
            color: root.selected ? Style.accentText : Style.textColor
        }
        Text {
            Layout.fillWidth: true
            text: root.label
            color: root.selected ? Style.accentText : Style.white
            font.pixelSize: 13
            font.bold: root.selected
            elide: Text.ElideRight
        }
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.clicked() }
}
