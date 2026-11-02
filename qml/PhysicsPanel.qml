import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// The Physics tab: choosing the solver, then the inputs its modules take
ColumnLayout {
    id: root

    // "solver", "fluid", "turbulence", "rheology", "energy", "gravity", "phases", or "regions"
    property string tool: "solver"

    readonly property var info: PhysicsSetup.solverInfo
    readonly property var values: PhysicsSetup.regionValues
    readonly property var modules: info.modules || []
    readonly property var fields: info.fields && info.fields.length > 0 ? info.fields[0].fields : []
    // The fields of this section's modules that the solver needs
    function sectionFields(section) {
        const byModule = {
            fluid: ["U", "p", "T"], turbulence: ["k", "epsilon", "omega", "nuTilda", "nut"], energy: ["T", "alphat"],
            gravity: ["p_rgh"], phases: []
        }
        return fields.filter(function(field) {
            return (byModule[section] || []).indexOf(field) >= 0 || (section === "phases" && field.indexOf(".") > 0)
        })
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

                // ── The solver ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "solver"
                    spacing: 8

                    SectionTitle { title: qsTr("Solver") }
                    Label {
                        Layout.fillWidth: true
                        visible: !PhysicsSetup.hasSolver
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: qsTr("Not chosen yet. Answer the questions below and Ryujin suggests one; Boundary Conditions, Numerics, and Run open once a solver is chosen.")
                    }
                    SolverCard {
                        visible: PhysicsSetup.hasSolver
                        solver: root.info
                        current: true
                        showsAction: false
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: (root.info.unfinished || []).length > 0
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.warningColor
                        text: qsTr("Ryujin cannot write this solver's case yet: %1.").arg((root.info.unfinished || []).join("; "))
                    }

                    SectionTitle { title: PhysicsSetup.hasSolver ? qsTr("Find another solver") : qsTr("Find a solver"); Layout.topMargin: 6 }
                    SolverWizard { Layout.fillWidth: true }

                    AdvancedSection {
                        Layout.topMargin: 6
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: 11
                            color: Style.textColor
                            text: qsTr("All solvers. Choosing one here skips the questions.")
                        }
                        SolverBrowser { Layout.fillWidth: true }
                    }
                }

                // ── Fluid properties ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "fluid"
                    spacing: 6
                    SectionTitle { title: qsTr("Fluid") }
                    SettingRow {
                        Layout.fillWidth: true
                        visible: root.modules.indexOf("incompressibleFlow") >= 0
                        label: qsTr("Kinematic viscosity ν (m²/s)")
                        hint: qsTr("1e-05 for air, 1e-06 for water")
                        value: root.values["incompressibleFlow.nu"] !== undefined ? root.values["incompressibleFlow.nu"] : 1e-05
                        onEdited: function(number) { if (number > 0) PhysicsSetup.setRegionValue("incompressibleFlow.nu", number) }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: root.modules.indexOf("incompressibleFlow") >= 0
                        Label { text: qsTr("Inlet velocity (m/s)"); font.pixelSize: 11; color: Style.textColor; Layout.fillWidth: true }
                        TextField {
                            Layout.preferredWidth: 110
                            implicitHeight: 26
                            font.pixelSize: 11
                            text: root.values["incompressibleFlow.inletVelocity"] || "(10 0 0)"
                            validator: RegularExpressionValidator { regularExpression: /\(\s*[-+0-9.eE]+\s+[-+0-9.eE]+\s+[-+0-9.eE]+\s*\)/ }
                            onEditingFinished: if (acceptableInput) PhysicsSetup.setRegionValue("incompressibleFlow.inletVelocity", text)
                            background: Rectangle { radius: 4; color: Style.fieldColor; border.color: parent.activeFocus ? Style.highlightColor : Style.handleColor }
                        }
                    }
                }

                // ── Turbulence ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "turbulence"
                    spacing: 6
                    SectionTitle { title: qsTr("Turbulence model") }
                    ComboBox {
                        id: turbulenceBox
                        Layout.fillWidth: true
                        implicitHeight: 28
                        font.pixelSize: 11
                        readonly property var models: root.info.turbulenceModels || []
                        model: models.map(function(name) { return PhysicsText.turbulenceModels[name] || name })
                        currentIndex: models.indexOf(root.values["turbulence.model"] || "kOmegaSST")
                        onActivated: function(index) { PhysicsSetup.setRegionValue("turbulence.model", models[index]) }
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: qsTr("%1 offers: %2").arg(root.info.id || "").arg(((root.info.tags || {}).turbulence || []).map(function(tag) { return PhysicsText.label(tag) }).join(", "))
                    }
                }

                // ── Viscosity ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "rheology"
                    spacing: 6
                    SectionTitle { title: qsTr("Viscosity model") }
                    ComboBox {
                        Layout.fillWidth: true
                        implicitHeight: 28
                        font.pixelSize: 11
                        readonly property var models: root.info.rheologyModels || []
                        model: models
                        currentIndex: models.indexOf(root.values["rheology.model"] || "Newtonian")
                        onActivated: function(index) { PhysicsSetup.setRegionValue("rheology.model", models[index]) }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: (root.values["rheology.model"] || "Newtonian") !== "Newtonian"
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.warningColor
                        text: qsTr("Ryujin cannot write non-Newtonian viscosity coefficients yet.")
                    }
                }

                // ── What the solver solves, for inputs not editable yet ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: ["energy", "gravity", "phases", "regions"].indexOf(root.tool) >= 0
                    spacing: 6
                    SectionTitle {
                        title: ({ energy: qsTr("Energy"), gravity: qsTr("Gravity"), phases: qsTr("Phases"), regions: qsTr("Regions") })[root.tool] || ""
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: ({
                            energy: qsTr("%1 solves for temperature.").arg(root.info.id || ""),
                            gravity: qsTr("%1 includes gravity, through p_rgh and constant/g. Setting g to zero turns it off without changing the solver.").arg(root.info.id || ""),
                            phases: qsTr("%1 solves two or more phases, each but the last of two with its own volume fraction.").arg(root.info.id || ""),
                            regions: qsTr("%1 couples fluid and solid regions, split from the mesh's cell zones by splitMeshRegions.").arg(root.info.id || "")
                        })[root.tool] || ""
                    }
                    ChipFlow {
                        items: root.tool === "regions" ? (root.info.fields || []).map(function(entry) { return entry.region })
                                                       : root.sectionFields(root.tool)
                        accent: true
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.warningColor
                        text: qsTr("Its settings are not editable yet, and Ryujin cannot write this part of the case.")
                    }
                }
            }
        }
    }
}
