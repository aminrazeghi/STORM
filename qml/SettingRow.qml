import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A labelled number
RowLayout {
    id: root

    property string label: ""
    property string hint: ""
    property alias value: field.value
    property alias integer: field.integer
    property alias minimum: field.minimum
    property alias blankIfNegative: field.blankIfNegative
    signal edited(double value)

    spacing: 4

    Label {
        Layout.fillWidth: true
        text: root.label
        font.pixelSize: 11
        color: Style.textColor
        elide: Text.ElideRight
    }
    NumberField {
        id: field
        Layout.preferredWidth: 60
        ToolTip.text: root.hint
        ToolTip.visible: hovered && root.hint !== ""
        ToolTip.delay: 500
        onEdited: function(number) { root.edited(number) }
    }
}
