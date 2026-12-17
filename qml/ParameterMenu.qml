import QtQuick
import QtQuick.Controls
import QtQml.Models
import PhysicsSetup
import "."

// How a number field's number is given: a constant, an expression typed into the field, or
// one of the project's parameters, those in the setting's unit first
Menu {
    id: root

    // The NumberField; a var, as that type uses this one
    required property var field

    property var rows: []
    readonly property string unit: field.settingUnit
    // The parameter that gives the number as it is, if one does
    readonly property string current: field.expression ? field.plain(field.expression.expression) : ""

    function rowsNow() {
        const fits = function(parameter) { return unit === "" || (parameter.unit || "") === "" || parameter.unit === unit }
        const all = PhysicsSetup.parameterList.map(function(parameter, at) {
            return { at: at, name: parameter.name, value: parameter.value, unit: parameter.unit || "", error: parameter.error || "",
                     comment: parameter.comment || "", fits: fits(parameter) }
        })
        const rank = function(row) { return unit !== "" && row.unit === unit ? 0 : row.fits ? 1 : 2 }
        return all.sort(function(a, b) { return rank(a) - rank(b) || a.at - b.at })
    }

    width: 236
    padding: 4
    onAboutToShow: rows = rowsNow()
    background: Rectangle {
        radius: 6
        color: Style.panelColor
        border.color: Style.handleColor
    }

    ParameterMenuItem {
        text: qsTr("Constant")
        marked: root.field.expression === null
        value: root.field.expression === null ? "" : root.field.format(root.field.expression.value !== undefined ? Number(root.field.expression.value) : root.field.value)
        tip: qsTr("A number of its own")
        onTriggered: root.field.useConstant()
    }
    ParameterMenuItem {
        text: qsTr("Expression…")
        marked: root.field.expression !== null && !root.rows.some(function(row) { return row.name === root.current })
        value: marked ? root.field.expression.expression : ""
        tip: qsTr("Type one into the field, such as 2*Uin or sqrt(k)")
        onTriggered: Qt.callLater(root.field.beginExpression)
    }
    MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Style.handleColor } }
    ParameterMenuItem {
        visible: root.rows.length === 0
        height: visible ? implicitHeight : 0
        enabled: false
        text: qsTr("No parameters yet")
    }
    // Inserted here, between the two separators
    Instantiator {
        model: root.rows
        delegate: ParameterMenuItem {
            required property var modelData
            text: modelData.name
            marked: modelData.name === root.current
            dimmed: !modelData.fits
            value: modelData.error !== "" ? "⚠" : root.field.compact(Number(modelData.value)) + (modelData.unit !== "" ? " " + modelData.unit : "")
            tip: modelData.error !== "" ? modelData.error
                 : modelData.fits ? modelData.comment : qsTr("In %1, and this is in %2").arg(modelData.unit).arg(root.unit)
            onTriggered: root.field.take(modelData.name)
        }
        onObjectAdded: function(index, object) { root.insertItem(4 + index, object) }
        onObjectRemoved: function(index, object) { root.removeItem(object) }
    }
    MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Style.handleColor } }
    ParameterMenuItem {
        visible: root.field.follows
        height: visible ? implicitHeight : 0
        enabled: root.field.path !== "" && root.field.expression === null
        text: qsTr("New Parameter from This Value")
        tip: qsTr("Makes a parameter of this number, which then gives it")
        onTriggered: root.field.makeParameter()
    }
    ParameterMenuItem {
        text: qsTr("Parameters…")
        enabled: ApplicationWindow.window !== null && ApplicationWindow.window.runAction !== undefined
        tip: qsTr("Edit the project's parameters (Ctrl+E)")
        onTriggered: root.field.showParameters()
    }
    ParameterMenuItem {
        visible: !root.field.follows
        height: visible ? implicitHeight : 0
        enabled: false
        text: qsTr("The value is used once")
    }
}
