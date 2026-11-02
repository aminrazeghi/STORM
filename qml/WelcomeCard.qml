import QtQuick
import QtQuick.Controls.impl
import QtQuick.Layouts
import "."

Rectangle {
    id: root

    required property string title
    required property string subtitle
    required property url iconSource
    signal clicked()

    Layout.fillWidth: true
    Layout.maximumWidth: 420
    implicitHeight: 72
    radius: 6
    color: hover.hovered ? Style.hoverColor : Style.panelColor
    border.color: hover.hovered ? Style.highlightColor : Style.handleColor

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.clicked() }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 12
        spacing: 16
        IconImage {
            sourceSize: Qt.size(30, 30)
            source: root.iconSource
            color: Style.highlightColor
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            Text { text: root.title; font.pixelSize: 13; font.bold: true; color: Style.white }
            Text { Layout.fillWidth: true; text: root.subtitle; font.pixelSize: 11; color: Style.textColor; elide: Text.ElideRight }
        }
    }
}
