import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A labelled point or direction: three numbers, reported as one array
RowLayout {
    id: root

    property string label: ""
    property string hint: ""
    property var value: [0, 0, 0]
    signal edited(var value)

    spacing: 4

    Label {
        Layout.fillWidth: true
        text: root.label
        font.pixelSize: 11
        color: Style.textColor
        elide: Text.ElideRight
    }
    Repeater {
        model: 3
        NumberField {
            required property int index
            Layout.preferredWidth: 46
            ToolTip.text: root.hint
            ToolTip.visible: hovered && root.hint !== ""
            ToolTip.delay: 500
            value: Number(root.value[index]) || 0
            onEdited: function(number) {
                const next = [Number(root.value[0]) || 0, Number(root.value[1]) || 0, Number(root.value[2]) || 0]
                next[index] = number
                root.edited(next)
            }
        }
    }
}
