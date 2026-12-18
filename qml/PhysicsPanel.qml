import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// The Physics tab: choosing the solver, then the inputs its modules take
ColumnLayout {
    id: root

    // "solver", "turbulence", "transport", "gravity", "operating", "phases", "energy", "heat-sources", or "regions"
    property string tool: "solver"

    readonly property var info: PhysicsSetup.solverInfo
    // Newtonian or not: a property of the fluid, so with its transport properties
    // A module's options by key, for a visibleIf that reads another of them
    function moduleValues(module) {
        const values = {}
        for (const option of (view.options || [])) {
            if (option.module === module)
                values[option.key] = option.value
        }
        return values
    }
    readonly property var rheology: (view.options || []).filter(function(option) { return option.module === "rheology" })
    // How a compressible fluid's density follows p and T, which decides its properties
    readonly property var density: (view.options || []).filter(function(option) { return option.module === "compressibleFlow" })
    readonly property bool unfinished: (info.unfinished || []).length > 0
    // The first region as the solver sees it (PhysicsSetup.regionView), kept current
    property var view: ({})
    function refresh() { view = PhysicsSetup.hasSolver ? PhysicsSetup.regionView() : ({}) }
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
                        text: qsTr("Not chosen yet. Answer the questions below and STORM suggests one; Boundary Conditions, Numerics, and Run open once a solver is chosen.")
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
                        text: qsTr("STORM cannot write this solver's case yet: %1.").arg((root.info.unfinished || []).join("; "))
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

                // ── Turbulence and viscosity: the modules' options ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "turbulence"
                    spacing: 6
                    SectionTitle { title: qsTr("Turbulence") }
                    Repeater {
                        model: (root.view.options || []).filter(function(option) { return option.module === "turbulence" })
                        ParameterField { required property var modelData; Layout.fillWidth: true; spec: modelData; siblings: root.moduleValues(modelData.module || "") }
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: qsTr("%1 offers: %2").arg(root.info.id || "").arg(((root.info.tags || {}).turbulence || []).map(function(tag) { return PhysicsText.label(tag) }).join(", "))
                    }
                }

                // ── Transport properties: the region's material ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "transport"
                    spacing: 6
                    SectionTitle { title: qsTr("Density"); visible: root.density.length > 0 }
                    Repeater {
                        model: root.density
                        ParameterField { required property var modelData; Layout.fillWidth: true; spec: modelData; siblings: root.moduleValues(modelData.module || "") }
                    }
                    SectionTitle { title: qsTr("Viscosity model"); visible: root.rheology.length > 0 }
                    Repeater {
                        model: root.rheology
                        ParameterField { required property var modelData; Layout.fillWidth: true; spec: modelData; siblings: root.moduleValues(modelData.module || "") }
                    }
                    SectionTitle { title: qsTr("Properties"); Layout.topMargin: 4 }
                    MaterialEditor {
                        Layout.fillWidth: true
                        visible: (root.view.materialKind || "") !== ""
                        ownerPath: root.view.path || ""
                        kind: root.view.materialKind || ""
                        name: (root.view.material || {}).name || ""
                        properties: (root.view.material || {}).properties || []
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: (root.view.materialKind || "") === ""
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: qsTr("Each phase has its own material: see Phases.")
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: (root.view.materialKind || "") === "solid"
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: (root.view.thermalDiffusivity || 0) > 0
                              ? qsTr("Thermal diffusivity κ / (ρ Cp): %1 m²/s").arg(Number(root.view.thermalDiffusivity).toPrecision(4))
                              : qsTr("The thermal diffusivity κ / (ρ Cp) needs a density, specific heat, and conductivity above 0.")
                    }
                }

                // ── Gravity ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "gravity"
                    spacing: 6
                    SectionTitle { title: qsTr("Gravity") }
                    Repeater {
                        model: (root.view.options || []).filter(function(option) { return option.module === "gravity" })
                        ParameterField { required property var modelData; Layout.fillWidth: true; spec: modelData; siblings: root.moduleValues(modelData.module || "") }
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.mutedText
                        text: qsTr("z is up in STORM's view. Setting g to zero turns gravity off without changing the solver.")
                    }
                }

                // ── Operating conditions ──
                OperatingConditions {
                    Layout.fillWidth: true
                    visible: root.tool === "operating"
                    operating: root.view.operating || ({})
                }

                // ── Phases ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "phases"
                    spacing: 6
                    Repeater {
                        model: root.view.collections || []
                        PhaseCollection { required property var modelData; Layout.fillWidth: true; collection: modelData }
                    }
                    // Volume of fluid's own options: refinement at the free surface
                    readonly property var vofOptions: (root.view.options || []).filter(function(option) { return option.module === "vof" })
                    SectionTitle { title: qsTr("Refinement at the free surface"); visible: parent.vofOptions.length > 0; Layout.topMargin: 6 }
                    Repeater {
                        model: parent.vofOptions
                        ParameterField { required property var modelData; Layout.fillWidth: true; spec: modelData; siblings: root.moduleValues(modelData.module || "") }
                    }
                }

                // ── Heat released in the region's volume ──
                AddonList {
                    Layout.fillWidth: true
                    visible: root.tool === "heat-sources"
                    view: root.view
                    addonId: "heatSource"
                    title: qsTr("Heat sources")
                    addText: qsTr("Add Heat Source")
                    emptyText: qsTr("No heat source in %1: heat only enters through its boundaries.").arg(root.view.name || qsTr("this region"))
                }

                // ── What the solver solves, for inputs not editable yet ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: ["energy", "regions"].indexOf(root.tool) >= 0
                    spacing: 6
                    SectionTitle { title: root.tool === "energy" ? qsTr("Energy") : qsTr("Regions") }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: root.tool === "energy" ? qsTr("%1 solves for temperature.").arg(root.info.id || "")
                              : qsTr("%1 couples fluid and solid regions, split from the mesh's cell zones by splitMeshRegions.").arg(root.info.id || "")
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: root.tool === "energy" && !root.unfinished
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: root.view.type === "solid"
                              ? qsTr("It conducts heat through the solid: ∂T/∂t = DT ∇²T, with the thermal diffusivity DT = κ / (ρ Cp) from the solid's material in Transport Properties. The starting temperature is in Initial Conditions, and each patch's temperature (fixed, insulated, or a gradient) in Boundary Conditions.")
                              : qsTr("It solves the sensible enthalpy h, from which T follows. The fluid's specific heat and Prandtl number are in Transport Properties, the starting temperature in Initial Conditions, and each patch's temperature in Boundary Conditions, on its Energy tab.")
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: root.unfinished
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.warningColor
                        text: qsTr("Its settings are not editable yet, and STORM cannot write this part of the case.")
                    }
                }

                IssueList { Layout.fillWidth: true; visible: root.tool !== "solver"; issues: root.view.issues || [] }
            }
        }
    }
}
