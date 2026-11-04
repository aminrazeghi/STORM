import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A box's minimum and maximum corner, one row per axis
GridLayout {
    id: root

    // [x, y, z] each
    required property var min
    required property var max
    signal edited(string kind, int axis, double value)

    columns: 3
    rowSpacing: 4
    columnSpacing: 4

    Item { implicitWidth: 12 }
    Repeater {
        model: [qsTr("Min"), qsTr("Max")]
        Label {
            required property string modelData
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: modelData
            font.pixelSize: 11
            color: Style.textColor
        }
    }
    Repeater {
        model: 9
        Item {
            id: cell
            required property int index
            readonly property int axis: Math.floor(index / 3)
            readonly property int column: index % 3
            Layout.fillWidth: column > 0
            Layout.preferredWidth: column > 0 ? 10 : 12
            implicitHeight: 26
            Label {
                visible: cell.column === 0
                anchors.verticalCenter: parent.verticalCenter
                text: ["x", "y", "z"][cell.axis]
                font.pixelSize: 11
                color: Style.textColor
            }
            NumberField {
                visible: cell.column > 0
                anchors.fill: parent
                value: (cell.column === 1 ? root.min : root.max)[cell.axis]
                onEdited: function(number) { root.edited(cell.column === 1 ? "min" : "max", cell.axis, number) }
            }
        }
    }
}
