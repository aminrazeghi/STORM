import QtQuick
import QtQuick.Layouts
import "."

// A line of the patch tables in the Geometry and Mesh tabs: what it is, its name,
// then whatever the tab puts at the end
Rectangle {
    id: root

    required property string name
    property string badge: "STL"
    property bool italic: false
    property bool active: false
    property int indent: 8
    // In the project tree: a group's items start under its label (30), an item's own
    // under its name (50), with a line down from their parent
    readonly property bool nested: indent >= 20
    property bool editable: true
    // Its patch type's colour, or none
    property color swatch: "transparent"
    default property alias trailing: endRow.data
    signal renamed(string newName)
    signal tapped()
    readonly property alias hovered: hover.hovered

    implicitHeight: 28
    color: hover.hovered ? Style.hoverColor : active ? Style.accentBackground : "transparent"

    HoverHandler { id: hover }
    TapHandler { onTapped: root.tapped() }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: root.indent
        anchors.rightMargin: 4
        spacing: 6

        Rectangle {
            visible: root.swatch.a > 0
            implicitWidth: 8
            implicitHeight: 8
            radius: 4
            color: root.swatch
        }
        Rectangle {
            implicitWidth: Math.max(24, badgeText.implicitWidth + 6)
            implicitHeight: 13
            radius: 2
            color: root.badge === "STL" ? "#4a78c2" : root.badge === "PATCH" ? "#3f8f8a" : "#7a7f8c"
            Text {
                id: badgeText
                anchors.centerIn: parent
                text: root.badge
                font.pixelSize: 8
                font.bold: true
                color: "#ffffff"
            }
        }
        PatchNameCell {
            Layout.fillWidth: true
            Layout.preferredHeight: 24
            name: root.name
            italic: root.italic
            editable: root.editable
            onRenamed: function(newName) { root.renamed(newName) }
        }
        RowLayout {
            id: endRow
            // A layout would otherwise share the row's room with the name
            Layout.fillWidth: false
            spacing: 2
        }
    }
    // A line down from the group, and a separator under the row from where it starts
    Rectangle {
        visible: root.nested
        x: root.indent - 12
        width: 1
        height: parent.height
        color: Style.handleColor
    }
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.nested ? root.indent : 0
        anchors.bottom: parent.bottom
        height: 1
        color: Style.handleColor
        opacity: 0.6
    }
}
