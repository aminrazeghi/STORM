import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A point's x, y, and z in one row; blank until it is set
RowLayout {
    id: root

    // [x, y, z], or null when not set
    property var point: null
    // For expressions (NumberField): what comes before each coordinate's index
    property string path: ""
    property string pointerPrefix: ""
    property string currentJson: ""
    signal edited(int axis, double value)

    spacing: 4

    Repeater {
        model: 3
        NumberField {
            required property int index
            Layout.fillWidth: true
            Layout.preferredWidth: 10
            value: root.point ? root.point[index] : 0
            blank: root.point === null || root.point === undefined
            path: root.path
            pointer: root.path !== "" ? root.pointerPrefix + index : ""
            currentJson: root.currentJson
            unit: "m"
            hint: ["x", "y", "z"][index] + " (m)"
            placeholderText: ["x", "y", "z"][index]
            onEdited: function(number) { root.edited(index, number) }
        }
    }
}
