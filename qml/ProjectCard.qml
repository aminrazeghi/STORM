import QtQuick
import QtQuick.Controls
import AppConfig
import "."

// A previous project and the picture of its view
Rectangle {
    id: root

    required property var modelData

    width: 220
    height: 176
    radius: 6
    color: cardHover.hovered ? Style.hoverColor : Style.panelColor
    border.color: cardHover.hovered ? Style.highlightColor : Style.handleColor

    ToolTip.text: modelData.file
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
            Image {
                anchors.fill: parent
                visible: root.modelData.preview !== ""
                source: root.modelData.preview
                // Replaced at each save, under the same name
                cache: false
                asynchronous: true
                fillMode: Image.PreserveAspectFit
            }
            Label {
                anchors.centerIn: parent
                visible: root.modelData.preview === ""
                text: qsTr("No picture yet")
                color: "#aab3c0"
                font.pixelSize: 10
            }
        }
        Label { text: root.modelData.name; width: parent.width; elide: Text.ElideRight; color: Style.white; font.pixelSize: 12; font.bold: true }
        Label { text: root.modelData.modified; color: Style.textColor; font.pixelSize: 9 }
    }
    HoverHandler { id: cardHover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: ProjectManager.openProject(root.modelData.file) }
}
