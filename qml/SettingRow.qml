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
    // The setting's scope path and its number's place in the value, for expressions
    // (NumberField); its unit, and its value as JSON for one at its default
    property alias path: field.path
    property alias pointer: field.pointer
    property alias unit: field.unit
    property alias currentJson: field.currentJson
    // NumberField's, for a number not a setting's: false for one that takes no expression,
    // and the expression its user keeps
    property alias evaluates: field.evaluates
    property alias keepsExpression: field.keepsExpression
    property alias keptExpression: field.keptExpression
    signal expressionEdited(string text)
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
        Layout.preferredWidth: 68
        hint: root.hint
        onExpressionEdited: function(text) { root.expressionEdited(text) }
        onEdited: function(number) { root.edited(number) }
    }
}
