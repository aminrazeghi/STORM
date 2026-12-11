import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// The Numerics tab: what the solver generates in fvSchemes and fvSolution, with choices
// for each entry. A change is kept as an override, and Reset goes back to the solver's.
ColumnLayout {
    id: root

    // "discretization", "solution", "relaxation", or "advanced" (residuals are in Run's Controls)
    property string tool: "discretization"

    property var view: ({})
    // Warnings about the numerics, such as VoF's momentum predictor for very viscous phases
    property var issues: []
    function refresh() {
        view = PhysicsSetup.hasSolver ? PhysicsSetup.numerics() : ({})
        issues = PhysicsSetup.hasSolver && view.region ? PhysicsSetup.issuesUnder("regions/" + view.region + "/numerics") : []
    }
    Component.onCompleted: refresh()
    onVisibleChanged: if (visible) refresh()
    Connections {
        target: PhysicsSetup
        function onRegionChanged() { root.refresh() }
        function onSolverChanged() { root.refresh() }
    }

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

                Label {
                    Layout.fillWidth: true
                    visible: root.view.algorithm === undefined
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Style.textColor
                    text: qsTr("STORM cannot generate this solver's numerics yet.")
                }

                IssueList { Layout.fillWidth: true; issues: root.issues }

                // ── Discretization: each fvSchemes dictionary ──
                Repeater {
                    model: root.tool === "discretization" ? (root.view.schemes || []) : []
                    ColumnLayout {
                        id: section
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 3
                        SectionTitle { title: section.modelData.label }
                        Repeater {
                            model: section.modelData.entries
                            NumericsEntryRow { required property var modelData; Layout.fillWidth: true; entry: modelData }
                        }
                    }
                }

                // ── Solution: the algorithm, then each equation's linear solver ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "solution"
                    spacing: 4
                    SectionTitle { title: root.view.algorithm || "" }
                    Repeater {
                        model: root.view.controls || []
                        ParameterField { required property var modelData; Layout.fillWidth: true; spec: modelData }
                    }
                    SectionTitle {
                        visible: (root.view.interfaceControls || []).length > 0
                        title: qsTr("Interface (MULES)")
                        Layout.topMargin: 6
                    }
                    Repeater {
                        model: root.view.interfaceControls || []
                        ParameterField { required property var modelData; Layout.fillWidth: true; spec: modelData }
                    }
                    SectionTitle { title: qsTr("Linear solvers"); Layout.topMargin: 6 }
                    Repeater {
                        model: root.view.solvers || []
                        LinearSolverRow { required property var modelData; Layout.fillWidth: true; solver: modelData; region: root.view.region }
                    }
                }

                // ── Relaxation ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "relaxation"
                    spacing: 4
                    SectionTitle { title: qsTr("Under-relaxation factors") }
                    Repeater {
                        model: root.view.relaxation || []
                        NumericsEntryRow {
                            required property var modelData
                            Layout.fillWidth: true
                            entry: modelData
                            numeric: true
                            prefix: modelData.kind === "equations" ? qsTr("Equation ") : qsTr("Field ")
                        }
                    }
                }

                // ── Advanced: every entry, as text ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "advanced"
                    spacing: 2
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: qsTr("Every entry the solver writes. An edited entry is kept as an override, and stays with the project if a model change removes the entry.")
                    }
                    Repeater {
                        model: root.tool === "advanced" ? (root.view.advanced || []) : []
                        NumericsEntryRow { required property var modelData; Layout.fillWidth: true; entry: modelData; free: true; prefix: modelData.file + "/" + (modelData.dictionary ? modelData.dictionary + "/" : "") }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: (root.view.dormant || []).length > 0
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.mutedText
                        text: qsTr("Kept for another solver or model: %1").arg((root.view.dormant || []).join(", "))
                    }
                }
            }
        }
    }
}
