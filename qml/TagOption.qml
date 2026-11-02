import QtQuick
import QtQuick.Layouts
import "."

// One answer of the solver wizard: a tag's name and what it means
Rectangle {
    id: root

    required property string tag
    property bool selected: false
    signal chosen()

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 16
    radius: 6
    color: selected ? Style.accentBackground : hover.hovered ? Style.hoverColor : Style.panelAltColor
    border.color: selected || hover.hovered ? Style.highlightColor : Style.handleColor
    border.width: selected ? 2 : 1

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.chosen() }

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 2
        Text {
            Layout.fillWidth: true
            text: PhysicsText.label(root.tag)
            color: root.selected ? Style.accentText : Style.white
            font.pixelSize: 12
            font.bold: true
            elide: Text.ElideRight
        }
        Text {
            Layout.fillWidth: true
            visible: text !== ""
            text: PhysicsText.description(root.tag)
            color: Style.textColor
            font.pixelSize: 10
            wrapMode: Text.Wrap
        }
    }
}
