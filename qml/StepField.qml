import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A whole number with + and - beside it
RowLayout {
    id: root

    property alias value: field.value
    property int minimum: 0
    property int maximum: 10
    signal edited(int value)

    spacing: 1

    NumberField {
        id: field
        Layout.preferredWidth: 36
        integer: true
        minimum: root.minimum
        onEdited: function(number) { root.edited(Math.min(number, root.maximum)) }
    }
    Column {
        spacing: 1
        Repeater {
            model: [{ text: "+", step: 1 }, { text: "−", step: -1 }]
            ToolButton {
                required property var modelData
                width: 16
                height: 12
                padding: 0
                enabled: root.enabled && (modelData.step > 0 ? field.value < root.maximum : field.value > root.minimum)
                onClicked: root.edited(field.value + modelData.step)
                contentItem: Text {
                    text: parent.modelData.text
                    font.pixelSize: 10
                    color: Style.textColor
                    opacity: parent.enabled ? 1 : 0.4
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle { color: parent.hovered ? Qt.rgba(1, 1, 1, 0.12) : Style.consoleBackground; border.color: Style.panelColor }
            }
        }
    }
}
