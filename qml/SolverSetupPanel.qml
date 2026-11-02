import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// What the chosen solver needs in the Boundary Conditions, Numerics, and Run tabs.
// These show what Ryujin would generate; editing them comes later.
ColumnLayout {
    id: root

    // "fields", "algorithm", or "steps"
    property string tool: "fields"
    readonly property var info: PhysicsSetup.solverInfo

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
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Style.textColor
                    text: qsTr("Solver: %1").arg(root.info.displayName ? root.info.displayName + " (" + root.info.id + ")" : qsTr("none"))
                }

                // ── Fields and their boundary conditions ──
                Repeater {
                    model: root.tool === "fields" ? (root.info.fields || []) : []
                    ColumnLayout {
                        id: regionFields
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 6
                        SectionTitle {
                            title: (root.info.fields || []).length > 1 ? qsTr("Fields of %1").arg(regionFields.modelData.region) : qsTr("Fields in 0/")
                        }
                        Repeater {
                            model: regionFields.modelData.fields
                            ColumnLayout {
                                required property string modelData
                                Layout.fillWidth: true
                                spacing: 3
                                Text { text: modelData; color: Style.white; font.pixelSize: 12; font.bold: true; font.family: "monospace" }
                                ChipFlow { items: PhysicsSetup.bcTypes(modelData) }
                            }
                        }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    visible: root.tool === "fields"
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Style.mutedText
                    text: qsTr("The conditions each field can take. Each patch starts from its type: inlets fixed velocity, outlets fixed pressure, walls no-slip with wall functions. A per-patch editor comes later.")
                }

                // ── Numerics ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "algorithm"
                    spacing: 6
                    SectionTitle { title: qsTr("Algorithm") }
                    Text {
                        Layout.fillWidth: true
                        text: PhysicsText.algorithms[root.info.algorithm] || qsTr("None: %1 has no pressure–velocity coupling").arg(root.info.id || "")
                        color: Style.white
                        font.pixelSize: 12
                        font.bold: true
                        wrapMode: Text.Wrap
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: ({
                            simple: qsTr("Steady: SIMPLE with consistent corrections (SIMPLEC), residual control at 1e-3, and relaxation 0.9."),
                            piso: qsTr("Transient: PISO, which is PIMPLE with one outer corrector, and time steps kept under a Courant number of 1."),
                            pimple: qsTr("Transient: PIMPLE with one outer and two pressure correctors, and time steps kept under a Courant number of 1."),
                            "density-based": qsTr("Transient: Kurganov's central scheme, and time steps kept under a Courant number of 0.2.")
                        })[root.info.algorithm] || ""
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.mutedText
                        text: qsTr("Schemes and solver settings follow OpenFOAM's tutorials. Editing them comes later.")
                    }
                }

                // ── Run ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "steps"
                    spacing: 6
                    SectionTitle { title: qsTr("Run steps") }
                    Repeater {
                        model: root.info.runSteps || []
                        RowLayout {
                            required property string modelData
                            required property int index
                            Layout.fillWidth: true
                            spacing: 8
                            Rectangle {
                                implicitWidth: 18
                                implicitHeight: 18
                                radius: 9
                                color: Style.accentBackground
                                Text { anchors.centerIn: parent; text: index + 1; font.pixelSize: 10; color: Style.accentText; font.bold: true }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: modelData
                                color: Style.white
                                font.pixelSize: 11
                                font.family: "monospace"
                                elide: Text.ElideRight
                            }
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.mutedText
                        text: qsTr("In the case directory, after the mesh. Running and monitoring the solver from Ryujin comes in a later phase.")
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: (root.info.unfinished || []).length > 0
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Style.warningColor
                    text: qsTr("Ryujin cannot write this solver's case yet: %1.").arg((root.info.unfinished || []).join("; "))
                }
            }
        }
    }
}
