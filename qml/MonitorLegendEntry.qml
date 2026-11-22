import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A curve of a monitor's graph in its legend: its colour, name, and latest value, dimmed
// while hidden; clicking it shows or hides the curve
Rectangle {
    id: root

    // {name, color, unit, location}
    property var curve: ({})
    property bool shown: true
    property string value: ""
    signal clicked()

    implicitWidth: row.implicitWidth + 10
    implicitHeight: 20
    radius: 3
    color: mouse.containsMouse ? Style.hoverColor : "transparent"
    border.color: root.shown ? Style.handleColor : "transparent"
    opacity: root.shown ? 1 : 0.55

    RowLayout {
        id: row
        anchors.centerIn: parent
        spacing: 4
        Rectangle { implicitWidth: 10; implicitHeight: 3; color: root.curve.color || Style.mutedText }
        Text {
            text: root.curve.name + (root.value !== "" ? "  " + root.value : "")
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
    ToolTip.text: (root.shown ? qsTr("Hide") : qsTr("Show")) + (root.curve.unit ? " · " + root.curve.unit : "")
    ToolTip.visible: mouse.containsMouse
    ToolTip.delay: 500
}
