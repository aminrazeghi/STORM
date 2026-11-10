import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// The Run tab: how long the run is and how often it writes, what it monitors as it
// runs, and running it
ColumnLayout {
    id: root

    // "controls", "monitors", or "run"
    property string tool: "controls"

    property var view: ({})
    property var controls: []
    // The convergence criteria: fvSolution's residualControl, one entry per equation
    property var residuals: []
    // The solver's processes, chosen when the project was created
    property int processors: 1
    function refresh() {
        processors = PhysicsSetup.hasSolver ? Math.max(1, Number(PhysicsSetup.value("case/run/processors")) || 1) : 1
        view = PhysicsSetup.hasSolver ? PhysicsSetup.regionView() : ({})
        controls = PhysicsSetup.hasSolver ? PhysicsSetup.runControls() : []
        residuals = PhysicsSetup.hasSolver ? (PhysicsSetup.numerics().residuals || []) : []
    }
    Component.onCompleted: refresh()
    onVisibleChanged: if (visible) refresh()
    Connections {
        target: PhysicsSetup
        function onRegionChanged() { root.refresh() }
        function onSolverChanged() { root.refresh() }
    }
    // Each kind of monitor, all in the one section
    readonly property var monitors: [
        { addon: "probes", title: qsTr("Probes"), placeholder: qsTr("e.g. outletProbes"),
          about: qsTr("Record fields at points every time step, in postProcessing/<name>/.") },
        { addon: "slice", title: qsTr("Slices"), placeholder: qsTr("e.g. midPlane"),
          about: qsTr("Write the fields on a plane at each write time, as VTK surfaces in postProcessing/<name>/.") },
        { addon: "forces", title: qsTr("Forces"), placeholder: qsTr("e.g. bodyForces"),
          about: qsTr("Sum pressure and viscous forces over patches every time step, in postProcessing/<name>/.") }
    ]

    spacing: 0

    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 0

            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: 10
                spacing: 8

                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "controls"
                    spacing: 4
                    SectionTitle { title: qsTr("Run controls") }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: root.processors > 1
                              ? qsTr("Runs in parallel on %1 processes: decomposePar, the solver with MPI, then reconstructPar. Set when the project was created.").arg(root.processors)
                              : qsTr("Runs serially, as set when the project was created.")
                    }
                    Repeater {
                        model: root.controls
                        ParameterField { required property var modelData; Layout.fillWidth: true; spec: modelData }
                    }

                    SectionTitle { title: qsTr("Convergence criteria"); Layout.topMargin: 6 }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: root.residuals.length > 0
                              ? qsTr("The run stops before its last iteration once every initial residual is below its value. Falling residuals do not by themselves mean the solution is right.")
                              : qsTr("This solver runs to its end time: it has no residual control.")
                    }
                    Repeater {
                        model: root.residuals
                        NumericsEntryRow { required property var modelData; Layout.fillWidth: true; entry: modelData; numeric: true }
                    }
                }

                Repeater {
                    model: root.tool === "monitors" ? root.monitors : []
                    ColumnLayout {
                        id: monitor
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        Layout.topMargin: index > 0 ? 8 : 0
                        spacing: 6
                        SectionTitle { title: monitor.modelData.title }
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: 11
                            color: Style.textColor
                            text: monitor.modelData.about
                        }
                        AddonInstances {
                            Layout.fillWidth: true
                            addonId: monitor.modelData.addon
                            addon: (root.view.addons || {})[monitor.modelData.addon] || ({})
                            patchNames: (root.view.patches || []).map(function(patch) { return patch.name })
                            placeholder: monitor.modelData.placeholder
                        }
                    }
                }

                SimulationPanel {
                    Layout.fillWidth: true
                    visible: root.tool === "run"
                }
            }
        }
    }
}
