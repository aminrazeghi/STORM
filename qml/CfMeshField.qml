import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// One cfMesh setting, as the control its kind needs. It reports the new value and
// leaves saving it to its user.
//   number:  a size or other scalar, 0 by default
//   integer: a count, 0 by default
//   count:   a count where a negative number is cfMesh's default, shown blank
//   vector:  three numbers
//   choice:  one of choices; with emptyLabel, the first entry is the empty value
//   text:    a word or name
//   bool:    a switch
ColumnLayout {
    id: root

    property string label: ""
    property string hint: ""
    property string kind: "number"
    property var value: 0
    property var choices: []
    property string emptyLabel: ""
    // The setting's path in cfMesh's, "boundaryLayers.nLayers", for expressions (NumberField)
    property string path: ""
    signal edited(var value)

    spacing: 6

    readonly property var shown: value === undefined || value === null ? fallback() : value
    function fallback() {
        if (kind === "vector")
            return [0, 0, 0]
        if (kind === "text" || kind === "choice")
            return ""
        if (kind === "bool")
            return false
        return 0
    }

    SettingRow {
        visible: root.kind === "number" || root.kind === "integer" || root.kind === "count"
        Layout.fillWidth: true
        label: root.label
        hint: root.hint
        integer: root.kind !== "number"
        blankIfNegative: root.kind === "count"
        minimum: 0
        path: root.path !== "" ? "mesh/cfMesh" : ""
        pointer: root.path.replace(/\./g, "/")
        value: Number(root.shown)
        onEdited: function(number) { root.edited(number) }
    }
    VectorSettingRow {
        visible: root.kind === "vector"
        Layout.fillWidth: true
        label: root.label
        hint: root.hint
        path: root.path !== "" ? "mesh/cfMesh" : ""
        pointerPrefix: root.path.replace(/\./g, "/") + "/"
        value: root.shown
        onEdited: function(vector) { root.edited(vector) }
    }
    ChoiceSettingRow {
        visible: root.kind === "choice"
        Layout.fillWidth: true
        label: root.label
        hint: root.hint
        value: String(root.shown)
        choices: root.choices
        emptyLabel: root.emptyLabel
        onEdited: function(text) { root.edited(text) }
    }
    TextSettingRow {
        visible: root.kind === "text"
        Layout.fillWidth: true
        label: root.label
        hint: root.hint
        value: String(root.shown)
        onEdited: function(text) { root.edited(text) }
    }
    AppCheckBox {
        visible: root.kind === "bool"
        Layout.fillWidth: true
        text: root.label
        ToolTip.text: root.hint
        ToolTip.visible: hovered && root.hint !== ""
        ToolTip.delay: 500
        checked: root.shown === true
        onToggled: root.edited(checked)
    }
}
