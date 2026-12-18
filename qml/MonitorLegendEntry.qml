import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A curve of a monitor's graph in its legend: its colour, name, and latest value, dimmed
// while hidden; clicking it shows or hides the curve
Rectangle {
    id: root

    // {name, label (shown instead of the name, as a residual's symbol), color, dashed, unit, location}
    property var curve: ({})
    property bool shown: true
    property string value: ""
    // No wider than its graph: a long name is cut short, whole in the tooltip
    property real maximumWidth: 1e6
    signal clicked()

    implicitWidth: Math.min(row.implicitWidth + 10, maximumWidth)
    implicitHeight: 20
    radius: 3
    color: mouse.containsMouse ? Style.hoverColor : "transparent"
    border.color: root.shown ? Style.handleColor : "transparent"
    opacity: root.shown ? 1 : 0.55

    RowLayout {
        id: row
        anchors.centerIn: parent
        spacing: 4
        // Its line: solid, or dashed where colours repeat
        Row {
            spacing: 2
            Repeater {
                model: root.curve.dashed ? 3 : 1
                Rectangle { width: root.curve.dashed ? 3 : 10; height: 3; color: root.curve.color || Style.mutedText }
            }
        }
        Text {
            id: label
            Layout.maximumWidth: root.maximumWidth - 30
            elide: Text.ElideRight
            text: (root.curve.label || root.curve.name) + (root.value !== "" ? "  " + root.value : "")
                  + (root.curve.location ? qsTr(" at %1").arg(root.curve.location) : "")
            color: Style.textColor
            font.pixelSize: 10
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
    ToolTip.text: (label.truncated ? label.text + "\n" : "") + (root.shown ? qsTr("Hide") : qsTr("Show"))
                  + (root.curve.unit ? " · " + root.curve.unit : "")
    ToolTip.visible: mouse.containsMouse
    ToolTip.delay: 500
}
