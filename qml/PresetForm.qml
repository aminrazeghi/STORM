import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// A preset of bcPresets.json for a patch: one to three inputs set every field's condition
ColumnLayout {
    id: root

    property string patchPath: ""
    property var presets: []
    property string current: ""
    // The usual one of each role first: a velocity inlet, a pressure outlet
    readonly property var usual: ["velocityInlet", "pressureOutlet", "wall", "opening"]
    function defaultChoice() {
        return current !== "" ? current
               : presets.some(function(entry) { return usual.indexOf(entry.id) >= 0 })
                 ? presets.find(function(entry) { return usual.indexOf(entry.id) >= 0 }).id
                 : (presets.length > 0 ? presets[0].id : "")
    }
    property string chosen: defaultChoice()
    property var inputs: ({})
    // The expressions inputs were given by, {key or key/index: text}: the settings the
    // preset makes of them follow them too
    property var expressions: ({})
    // The form is shared by every patch: another patch starts from its own preset and the
    // inputs' defaults, not from what was typed for the one before
    onPatchPathChanged: {
        inputs = ({})
        expressions = ({})
        chosen = Qt.binding(defaultChoice)
    }

    readonly property var preset: {
        for (const entry of presets) {
            if (entry.id === chosen)
                return entry
        }
        return null
    }
    function inputValue(spec) { return inputs[spec.key] !== undefined ? inputs[spec.key] : spec.default }
    function values() {
        const all = {}
        for (const spec of (preset ? preset.inputs : []))
            all[spec.key] = inputValue(spec)
        return all
    }

    spacing: 4

    ChoiceSettingRow {
        Layout.fillWidth: true
        label: qsTr("Preset")
        value: root.preset ? root.preset.label : ""
        choices: root.presets.map(function(entry) { return entry.label })
        onEdited: function(label) {
            root.chosen = root.presets.find(function(entry) { return entry.label === label }).id
            root.inputs = ({})
            root.expressions = ({})
        }
    }
    Repeater {
        model: root.preset ? root.preset.inputs : []
        ParameterField {
            required property var modelData
            Layout.fillWidth: true
            spec: Object.assign({}, modelData, { value: root.inputValue(modelData) })
            siblings: root.values()
            writes: false
            keepsExpressions: true
            keptExpressions: {
                const kept = {}
                for (const key in root.expressions) {
                    if (key === modelData.key || key.startsWith(modelData.key + "/"))
                        kept[key.slice(modelData.key.length + 1)] = root.expressions[key]
                }
                return kept
            }
            onExpressionEdited: function(pointer, text) {
                const next = Object.assign({}, root.expressions)
                const key = pointer === "" ? modelData.key : modelData.key + "/" + pointer
                if (text === "")
                    delete next[key]
                else
                    next[key] = text
                root.expressions = next
            }
            onEdited: function(value) {
                const next = Object.assign({}, root.inputs)
                next[modelData.key] = value
                root.inputs = next
            }
        }
    }
    AppButton {
        text: qsTr("Apply preset")
        implicitHeight: 26
        onClicked: PhysicsSetup.applyPresetJson(root.patchPath, root.chosen, JSON.stringify(root.values()),
                                                  JSON.stringify(root.expressions))
    }
}
