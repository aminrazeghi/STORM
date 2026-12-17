import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// How a new project runs: serially, or in parallel with a number of processes for
// meshing and for the solver; the numerical precision, which only the OpenFOAM build
// decides; and, under Advanced, how its files are written
ColumnLayout {
    id: root

    readonly property bool parallel: parallelBox.checked
    // The counts as typed, read when the project is created: a field's own edit is
    // reported only when it loses focus, which clicking Create may not do
    readonly property int meshProcessors: parallel ? count(meshField) : 1
    readonly property int solverProcessors: parallel ? count(solverField) : 1
    readonly property bool acceptable: !parallel || (meshField.acceptableInput && solverField.acceptableInput)

    // How its files are written, {key: value}: only what was changed from the defaults
    readonly property var writeSettings: writeForm.chosen

    function count(field) { return field.acceptableInput ? parseInt(field.text) : 1 }
    function reset() {
        serialBox.checked = true
        meshField.text = "4"
        solverField.text = "4"
        advanced.open = false
        writeForm.reset()
    }

    spacing: 4

    Label { text: qsTr("Processors"); color: Style.textColor; font.pixelSize: 11 }
    ButtonGroup { id: mode }
    AppCheckBox { id: serialBox; text: qsTr("Serial"); checked: true; ButtonGroup.group: mode }
    AppCheckBox { id: parallelBox; text: qsTr("Parallel"); ButtonGroup.group: mode }
    GridLayout {
        Layout.leftMargin: 22
        columns: 2
        columnSpacing: 8
        rowSpacing: 4
        enabled: root.parallel
        opacity: enabled ? 1 : 0.5

        Label { text: qsTr("Meshing: number of processors"); color: Style.textColor; font.pixelSize: 11 }
        NumberField {
            id: meshField
            evaluates: false
            Layout.preferredWidth: 60
            integer: true
            minimum: 1
            value: 4
            ToolTip.text: qsTr("snappyHexMesh runs on this many processes with MPI; cfMesh runs serially")
            ToolTip.visible: hovered
            ToolTip.delay: 500
        }
        Label { text: qsTr("Solver: number of processors"); color: Style.textColor; font.pixelSize: 11 }
        NumberField {
            id: solverField
            evaluates: false
            Layout.preferredWidth: 60
            integer: true
            minimum: 1
            value: 4
            ToolTip.text: qsTr("The case is decomposed, solved with MPI on this many processes, and reconstructed")
            ToolTip.visible: hovered
            ToolTip.delay: 500
        }
    }

    Label { text: qsTr("Numerical accuracy"); color: Style.textColor; font.pixelSize: 11; Layout.topMargin: 6 }
    AppCheckBox {
        text: qsTr("Double Precision")
        // OpenFOAM's build decides it: the one STORM ships is double precision, and
        // another would need its own binaries
        checked: true
        enabled: false
    }
    Label {
        Layout.fillWidth: true
        Layout.leftMargin: 22
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("Fixed by the OpenFOAM build in use. Another precision needs other OpenFOAM binaries, which STORM does not ship yet.")
    }

    AdvancedSection {
        id: advanced
        Layout.topMargin: 8
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 10
            color: Style.mutedText
            text: qsTr("How meshes, fields, and time directories are written. They can be changed later from the gear in the project panel.")
        }
        WriteSettingsForm {
            id: writeForm
            Layout.fillWidth: true
            writes: false
        }
    }
}
