import QtQuick
import QtQuick.Controls
import "."

// A bundled example and its picture; clicking it makes a project of it
Rectangle {
    id: root

    required property var modelData
    signal chosen(string id)

    width: 220
    height: 176
    radius: 6
    color: cardHover.hovered ? Style.hoverColor : Style.panelColor
    border.color: cardHover.hovered ? Style.highlightColor : Style.handleColor

    ToolTip.text: qsTr("%1\n%2\nOpens a copy in your projects folder.").arg(modelData.description).arg(modelData.source)
    ToolTip.visible: cardHover.hovered
    ToolTip.delay: 700

    Column {
        anchors.fill: parent
        anchors.margins: 6
        spacing: 4
        Rectangle {
            width: parent.width
            height: 124
            radius: 4
            color: Style.viewBackground
            clip: true
            Image {
                anchors.fill: parent
                visible: root.modelData.preview !== ""
                source: root.modelData.preview
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
            }
        }
        Label { text: root.modelData.title; width: parent.width; elide: Text.ElideRight; color: Style.white; font.pixelSize: 12; font.bold: true }
        Label { text: root.modelData.description; width: parent.width; elide: Text.ElideRight; color: Style.textColor; font.pixelSize: 9 }
    }
    HoverHandler { id: cardHover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.chosen(root.modelData.id) }
}
