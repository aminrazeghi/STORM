import QtQuick
import QtQuick.Controls.impl
import QtQuick.Layouts
import "."

// A group in the project tree: what it is, a summary, and whether it is open
Rectangle {
    id: root

    required property string label
    property string summary: ""
    property url iconSource
    property bool selected: false
    property bool expanded: true
    property bool expandable: true
    signal tapped()
    signal toggled()

    implicitHeight: 40
    radius: 4
    color: hover.hovered ? Style.hoverColor : selected ? Style.accentBackground : "transparent"

    HoverHandler { id: hover }
    TapHandler { onTapped: root.tapped() }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 4
        anchors.rightMargin: 5
        spacing: 6

        Text {
            Layout.preferredWidth: 12
            text: !root.expandable ? "" : root.expanded ? "▾" : "▸"
            color: Style.textColor
            font.pixelSize: 11
            horizontalAlignment: Text.AlignHCenter
            TapHandler { onTapped: root.toggled() }
        }
        IconImage {
            sourceSize: Qt.size(18, 18)
            source: root.iconSource
            color: Style.highlightColor
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 1
            Text { Layout.fillWidth: true; text: root.label; color: Style.white; font.pixelSize: 11; elide: Text.ElideRight }
            Text { Layout.fillWidth: true; text: root.summary; visible: text !== ""; color: Style.mutedText; font.pixelSize: 9; elide: Text.ElideRight }
        }
    }
}
