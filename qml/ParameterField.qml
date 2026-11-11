import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// One setting of a catalog (common.schema.json's parameter): drawn by its type, and
// written back to its scope path. spec is a parameter of PhysicsSetup's views, with its
// value and path; siblings hold the values its visibleIf condition reads.
ColumnLayout {
    id: root

    property var spec: ({})
    property var siblings: ({})
    // For a fieldValue: the field's kind, scalar or vector
    property string fieldKind: ""
    // The patches a "patches" setting chooses from
    property var patchNames: []
    property bool showAdvanced: false
    // Written somewhere other than through setValue, such as a preset's inputs
    property bool writes: true
    signal edited(var value)

    readonly property string type: spec.type || ""
    readonly property var value: spec.value
    // A list from C++ arrives as a sequence, not a JavaScript array: a copy as an array,
    // or null for anything else
    function list(candidate) {
        if (candidate === undefined || candidate === null || typeof candidate !== "object" || typeof candidate.length !== "number")
            return null
        return Array.prototype.slice.call(candidate)
    }
    readonly property var valueList: list(value) !== null ? list(value) : (value && typeof value === "object" ? list(value.value) : null)
    readonly property bool isVector: type === "vector" || ((type === "fieldValue" || type === "function1")
                                                           && (fieldKind === "vector" || (valueList !== null && valueList.length === 3)))
    readonly property string title: (spec.label || spec.key || "") + (spec.unit ? " (" + spec.unit + ")" : "")

    function holds(condition) {
        if (!condition)
            return true
        for (const key in condition) {
            const wanted = condition[key]
            const actual = siblings[key]
            const choices = list(wanted)
            if (choices !== null ? choices.indexOf(actual) < 0
                : (wanted !== null && typeof wanted === "object") ? actual === wanted.not : actual !== wanted)
                return false
        }
        return true
    }
    function write(newValue) {
        edited(newValue)
        if (writes && spec.path)
            PhysicsSetup.setValueJson(spec.path, JSON.stringify(newValue) || "")
    }

    visible: holds(spec.visibleIf) && (showAdvanced || spec.level !== "expert") && type !== ""
    spacing: 2

    SettingRow {
        Layout.fillWidth: true
        visible: !root.isVector && ["number", "integer", "fieldValue", "function1"].indexOf(root.type) >= 0
        label: root.title
        hint: root.spec.description || ""
        integer: root.type === "integer"
        minimum: root.spec.min !== undefined ? root.spec.min : -2147483647
        value: typeof root.value === "number" ? root.value
               : (root.value && typeof root.value.value === "number") ? root.value.value : 0
        onEdited: function(number) { root.write(number) }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        visible: root.isVector
        label: root.title
        hint: root.spec.description || ""
        value: root.valueList !== null && root.valueList.length === 3 ? root.valueList : [0, 0, 0]
        onEdited: function(vector) { root.write(vector) }
    }
    AppCheckBox {
        visible: root.type === "bool"
        text: root.title
        checked: root.value === true
        onToggled: root.write(checked)
        ToolTip.text: root.spec.description || ""
        ToolTip.visible: hovered && ToolTip.text !== ""
        ToolTip.delay: 500
    }
    ChoiceSettingRow {
        Layout.fillWidth: true
        visible: root.type === "enum"
        label: root.title
        hint: root.spec.description || ""
        value: root.value !== undefined && root.value !== null ? String(root.value) : ""
        choices: (root.spec.enum || []).map(function(entry) { return typeof entry === "string" ? entry : entry.value })
        onEdited: function(text) { root.write(text) }
    }
    TextSettingRow {
        Layout.fillWidth: true
        visible: root.type === "word" || root.type === "string" || root.type === "words"
        label: root.title
        hint: root.type === "words" ? qsTr("Separated by spaces") : (root.spec.description || "")
        value: root.list(root.value) !== null ? root.list(root.value).join(" ") : (root.value || "")
        onEdited: function(text) {
            root.write(root.type === "words" ? text.split(/\s+/).filter(function(word) { return word !== "" }) : text)
        }
    }
    PointListField {
        Layout.fillWidth: true
        visible: root.type === "points"
        title: root.title
        points: root.list(root.value) !== null ? root.list(root.value).map(function(point) { return root.list(point) || [0, 0, 0] }) : []
        onEdited: function(points) { root.write(points) }
    }
    PatchListField {
        Layout.fillWidth: true
        visible: root.type === "patches"
        title: root.title
        patchNames: root.patchNames
        chosen: root.list(root.value) || []
        onEdited: function(patches) { root.write(patches) }
    }
    SelectorField {
        Layout.fillWidth: true
        visible: root.type === "selector"
        title: root.title
        selector: root.value && typeof root.value === "object" ? root.value : null
        onEdited: function(selector) { root.write(selector) }
    }
}
