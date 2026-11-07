import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A point's x, y, and z in one row; blank until it is set
RowLayout {
    id: root

    // [x, y, z], or null when not set
    property var point: null
    signal edited(int axis, double value)

    spacing: 4

    Repeater {
        model: 3
        NumberField {
            required property int index
            Layout.fillWidth: true
            Layout.preferredWidth: 10
            value: root.point ? root.point[index] : 0
            text: root.point ? format(value) : ""
            placeholderText: ["x", "y", "z"][index]
            ToolTip.text: ["x", "y", "z"][index] + " (m)"
            ToolTip.visible: hovered
            ToolTip.delay: 500
            onEdited: function(number) { root.edited(index, number) }
        }
    }
}
