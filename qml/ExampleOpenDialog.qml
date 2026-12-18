import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import "."

// Before an example opens: how many processes it meshes and runs on. Starts from the
// counts the example was set up with, no more than this machine's cores
Dialog {
    id: root

    property var example: ({})
    readonly property int cores: ProjectManager.processorCount()
    // snappyHexMesh runs in parallel; an imported mesh or blockMesh does not
    readonly property bool meshesInParallel: example.mesh === "snappyHexMesh"
    readonly property bool acceptable: meshField.acceptableInput && solverField.acceptableInput

    signal chosen(string id, int meshProcessors, int solverProcessors)

    function ask(chosen) {
        example = chosen
        const mesh = Math.min(chosen.meshProcessors || 1, cores)
        const solver = Math.min(chosen.solverProcessors || 1, cores)
        meshField.value = mesh
        meshField.text = String(mesh)
        solverField.value = solver
        solverField.text = String(solver)
        open()
    }
    function openIt() {
        if (!acceptable)
            return
        close()
        chosen(example.id, meshesInParallel ? parseInt(meshField.text) : 1, parseInt(solverField.text))
    }

    modal: true
    title: qsTr("Open %1").arg(example.title || "")
    width: 440
    background: Rectangle { color: Style.panelColor; border.color: Style.handleColor; radius: 8 }

    contentItem: ColumnLayout {
        spacing: 8
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 11
            text: qsTr("A copy of the example is made in your projects folder. Choose how many processes it uses; 1 runs serially.")
        }
        GridLayout {
            columns: 2
            columnSpacing: 8
            rowSpacing: 6
            Label {
                text: qsTr("Meshing: number of processors")
                color: Style.textColor
                font.pixelSize: 11
                visible: root.meshesInParallel
            }
            NumberField {
                id: meshField
                visible: root.meshesInParallel
                evaluates: false
                Layout.preferredWidth: 60
                integer: true
                minimum: 1
                ToolTip.text: qsTr("snappyHexMesh runs on this many processes with MPI")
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
                ToolTip.text: qsTr("The case is decomposed, solved with MPI on this many processes, and reconstructed")
                ToolTip.visible: hovered
                ToolTip.delay: 500
            }
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Style.mutedText
            font.pixelSize: 10
            text: {
                const processes = function(n) { return n === 1 ? qsTr("1 process") : qsTr("%1 processes").arg(n) }
                const mesh = root.example.meshProcessors || 1
                const solver = root.example.solverProcessors || 1
                const own = root.meshesInParallel
                        ? qsTr("The example was set up for %1 for meshing and %2 for the solver.").arg(processes(mesh)).arg(processes(solver))
                        : qsTr("The example was set up for %1 for the solver.").arg(processes(solver))
                return own + " " + (root.cores === 1 ? qsTr("This machine has 1 core.") : qsTr("This machine has %1 cores.").arg(root.cores))
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 4
            spacing: 6
            AppButton { text: qsTr("Cancel"); implicitWidth: 80; onClicked: root.close() }
            AppButton {
                text: qsTr("Open")
                implicitWidth: 80
                primary: true
                enabled: root.acceptable
                onClicked: root.openIt()
            }
        }
    }
}
