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
    // For expressions (NumberField): the setting's scope path, what comes before each
    // component's index in its value ("" for a vector, "value/" for a field value), its
    // unit, and its value as JSON
    property string path: ""
    property string pointerPrefix: ""
    property string unit: ""
    property string currentJson: ""
    // Kept by the user of a vector that is no setting (NumberField): by component
    property bool evaluates: true
    property bool keepsExpression: false
    property var keptExpressions: ({})
    signal expressionEdited(int index, string text)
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
            Layout.preferredWidth: 56
            hint: root.hint
            path: root.path
            pointer: root.path !== "" ? root.pointerPrefix + index : ""
            unit: root.unit
            currentJson: root.currentJson
            evaluates: root.evaluates
            keepsExpression: root.keepsExpression
            keptExpression: root.keptExpressions[index] || ""
            onExpressionEdited: function(text) { root.expressionEdited(index, text) }
            value: Number(root.value[index]) || 0
            onEdited: function(number) {
                const next = [Number(root.value[0]) || 0, Number(root.value[1]) || 0, Number(root.value[2]) || 0]
                next[index] = number
                root.edited(next)
            }
        }
    }
}
