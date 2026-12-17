import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// One generated entry: a choice from its options, a number, or free text; marked and
// resettable when overridden
RowLayout {
    id: root

    property var entry: ({})
    property bool numeric: false
    property bool free: false
    property string prefix: ""

    readonly property var choices: entry.choices || []
    readonly property bool choosable: !free && !numeric && choices.length > 0

    spacing: 4

    Label {
        Layout.preferredWidth: root.free ? 150 : 110
        // Greek letters (ε, ω) except in the Advanced table, which is the file as written
        text: root.prefix + (root.free ? root.entry.key : (root.entry.display || root.entry.key))
        font.pixelSize: 11
        font.family: "monospace"
        color: root.entry.overridden ? Style.accentText : Style.textColor
        elide: Text.ElideMiddle
        ToolTip.text: root.prefix + root.entry.key
        ToolTip.visible: keyHover.hovered
        HoverHandler { id: keyHover }
    }
    ComboBox {
        Layout.fillWidth: true
        visible: root.choosable
        implicitHeight: 26
        font.pixelSize: 11
        // The current value stays listed even when no option matches it
        readonly property var options: root.choices.some(function(choice) { return choice.value === root.entry.text })
                                       ? root.choices : [{ value: root.entry.text, label: root.entry.text }].concat(root.choices)
        model: options.map(function(choice) { return choice.label })
        currentIndex: options.findIndex(function(choice) { return choice.value === root.entry.text })
        onActivated: function(index) { PhysicsSetup.setValueJson(root.entry.path, JSON.stringify(options[index].value) || "") }
    }
    NumberField {
        Layout.fillWidth: true
        visible: root.numeric
        value: Number(root.entry.value) || 0
        path: root.numeric && root.entry.path ? root.entry.path : ""
        // Counts: nCorrectors, nAlphaSubCycles, maxIter
        integer: /^(n[A-Z]|maxIter|minIter|pRefCell)/.test(root.entry.key || "")
        minimum: 0
        onEdited: function(number) { PhysicsSetup.setValueJson(root.entry.path, JSON.stringify(number) || "") }
    }
    TextField {
        Layout.fillWidth: true
        visible: !root.choosable && !root.numeric
        implicitHeight: 26
        font.pixelSize: 11
        text: root.entry.text || ""
        selectByMouse: true
        onEditingFinished: if (text !== root.entry.text) PhysicsSetup.setValueJson(root.entry.path, JSON.stringify(text) || "")
    }
    ToolButton {
        implicitWidth: 22
        implicitHeight: 22
        visible: root.entry.overridden === true
        text: "↺"
        ToolTip.text: qsTr("Back to the solver's")
        ToolTip.visible: hovered
        onClicked: PhysicsSetup.setValueJson(root.entry.path, JSON.stringify(undefined) || "")
    }
}
