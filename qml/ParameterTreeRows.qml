import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import PhysicsSetup
import "."

// The project's parameters in the project tree: how many there are, and the key ones
// (★ in the Parameters window) with their values. Choosing any opens the window.
ColumnLayout {
    id: root

    property var chosen: ({})
    signal itemChosen(var item)
    property bool open: true

    readonly property var all: PhysicsSetup.parameterList
    readonly property var keys: all.filter(function(parameter) { return parameter.key === true })
    function formatted(parameter) {
        if (parameter.error)
            return "⚠"
        const number = Number(parameter.value)
        const magnitude = Math.abs(number)
        const text = magnitude !== 0 && (magnitude < 1e-3 || magnitude >= 1e7) ? Number(number.toPrecision(4)).toExponential().replace("e+", "e")
                                                                                : String(Number(number.toPrecision(6)))
        return "= " + text + (parameter.unit ? " " + parameter.unit : "")
    }

    spacing: 0
    visible: ProjectManager.hasCase

    TreeHeader {
        Layout.fillWidth: true
        label: qsTr("Parameters")
        summary: root.all.length > 0 ? String(root.all.length) : qsTr("none")
        iconSource: "../icons/tool-parameters.svg"
        expanded: root.open
        expandable: root.keys.length > 0
        selected: root.chosen.kind === "parameters"
        onToggled: root.open = !root.open
        onTapped: root.itemChosen({ kind: "parameters" })
    }
    Column {
        Layout.fillWidth: true
        visible: root.open
        Repeater {
            model: root.keys
            PatchTableRow {
                required property var modelData
                width: parent.width
                indent: 30
                editable: false
                name: modelData.name + "  " + root.formatted(modelData)
                badge: "KEY"
                ToolTip.text: modelData.expression + (modelData.comment ? "\n" + modelData.comment : "")
                ToolTip.visible: hovered
                ToolTip.delay: 500
                onTapped: root.itemChosen({ kind: "parameters", id: modelData.name })
            }
        }
    }
}
