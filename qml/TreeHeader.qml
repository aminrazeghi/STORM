import QtQuick
import QtQuick.Controls.impl
import QtQuick.Layouts
import "."

// A group in the project tree: what it is, a summary, whether it is open, and whatever
// goes at its end (an eye). A gap above sets it apart from the group before.
Item {
    id: root

    required property string label
    property string summary: ""
    property url iconSource
    property bool selected: false
    property bool expanded: true
    property bool expandable: true
    property real gap: 6
    default property alias trailing: endRow.data
    signal tapped()
    signal toggled()

    implicitHeight: 40 + gap

    Rectangle {
        id: body
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 40
        radius: 4
        color: hover.hovered ? Style.hoverColor : root.selected ? Style.accentBackground : "transparent"
        HoverHandler { id: hover }
        TapHandler { onTapped: root.tapped() }
    }

    RowLayout {
        anchors.fill: body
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
        RowLayout {
            id: endRow
            // A layout would otherwise share the row's room with the name
            Layout.fillWidth: false
            spacing: 2
        }
    }
}
