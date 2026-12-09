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
    // Selected in the view (VtkViewport.selectedObjects): a cyan mark at its start
    property bool picked: false
    // -1 for no fold arrow, else whether what it holds shows; the arrow emits foldToggled
    property int foldState: -1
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
    // Ctrl+click: adds it to the view's selection, or takes it out
    signal ctrlTapped()
    // Shift+click (with Ctrl, adding): selects from the last row clicked to this one
    signal shiftTapped(bool adding)
    // Whether Shift+click selects a range here; elsewhere it is a click
    property bool rangeSelectable: false
    // Right-click, at a point in the row
    signal contextRequested(real x, real y)
    signal foldToggled()
    readonly property alias hovered: hover.hovered

    implicitHeight: 28
    color: hover.hovered ? Style.hoverColor : active ? Style.accentBackground
         : picked ? Qt.rgba(Style.objectSelectionColor.r, Style.objectSelectionColor.g, Style.objectSelectionColor.b, 0.12) : "transparent"

    HoverHandler { id: hover }
    TapHandler {
        id: tap
        onTapped: function(eventPoint) {
            // The fold arrow's own spot folds, and selects nothing
            if (root.foldState >= 0 && eventPoint.position.x < root.indent + 14)
                root.foldToggled()
            else if (root.rangeSelectable && (tap.point.modifiers & Qt.ShiftModifier))
                root.shiftTapped((tap.point.modifiers & Qt.ControlModifier) !== 0)
            else if (tap.point.modifiers & Qt.ControlModifier)
                root.ctrlTapped()
            else
                root.tapped()
        }
    }
    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: function(eventPoint) { root.contextRequested(eventPoint.position.x, eventPoint.position.y) }
    }
    Rectangle {
        visible: root.picked
        x: Math.max(0, root.indent - 9)
        anchors.verticalCenter: parent.verticalCenter
        width: 3
        height: parent.height - 8
        radius: 1.5
        color: Style.objectSelectionColor
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: root.indent
        anchors.rightMargin: 4
        spacing: 6

        Text {
            visible: root.foldState >= 0
            Layout.preferredWidth: 10
            text: root.foldState > 0 ? "▾" : "▸"
            color: Style.mutedText
            font.pixelSize: 10
            horizontalAlignment: Text.AlignHCenter
        }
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
