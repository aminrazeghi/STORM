import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// The linear solver of one equation: a preset, and its tolerances
ColumnLayout {
    id: root

    property var solver: ({})
    property string region: ""

    readonly property var presets: solver.presets || []
    readonly property var tolerances: (solver.entries || []).filter(function(entry) {
        return ["tolerance", "relTol", "maxIter", "nSweeps", "cAlpha", "nAlphaCorr", "nAlphaSubCycles"].indexOf(entry.key) >= 0
    })

    spacing: 2

    RowLayout {
        Layout.fillWidth: true
        Text { text: root.solver.display || root.solver.key; color: Style.white; font.pixelSize: 12; font.bold: true; font.family: "monospace"; Layout.preferredWidth: 110; elide: Text.ElideRight }
        ComboBox {
            Layout.fillWidth: true
            implicitHeight: 26
            font.pixelSize: 11
            readonly property var options: root.solver.preset === "" ? [{ id: "", label: qsTr("Other (see Advanced)") }].concat(root.presets) : root.presets
            model: options.map(function(preset) { return preset.label })
            currentIndex: options.findIndex(function(preset) { return preset.id === root.solver.preset })
            onActivated: function(index) { if (options[index].id !== "") PhysicsSetup.setLinearSolver(root.region, root.solver.key, options[index].id) }
        }
    }
    Repeater {
        model: root.tolerances
        NumericsEntryRow { required property var modelData; Layout.fillWidth: true; Layout.leftMargin: 8; entry: modelData; numeric: true }
    }
}
