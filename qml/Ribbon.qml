import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import PhysicsSetup
import "."

// The workflow's tabs, and the commands of the one showing. A section shows its settings
// in the right panel, and an action does something at once.
FloatingPanel {
    id: root

    property string currentTab: "geometry"
    property string currentTool: ""
    property bool meshImported: false
    property bool searchEnabled: true
    signal tabSelected(string tab)
    signal toolSelected(string tab, string tool)
    signal actionTriggered(string action)

    readonly property var tabs: [
        { id: "geometry", label: qsTr("Geometry"), enabled: true },
        { id: "hexmesh", label: qsTr("Background Mesh"), enabled: !root.meshImported },
        { id: "mesh", label: qsTr("Meshing"), enabled: true },
        // Only for an OpenFOAM installation that ships cartesianMesh
        { id: "cfmesh", label: qsTr("cfMesh"), enabled: ConfigManager.cfMeshAvailable && ProjectManager.hasCase,
          why: ConfigManager.cfMeshAvailable ? qsTr("Open a project first")
                                             : qsTr("The OpenFOAM in use has no cfMesh. Choose one that has it in Preferences") },
        { id: "physics", label: qsTr("Physics"), enabled: ProjectManager.hasCase, why: qsTr("Open a project first") },
        // The solver decides what these hold
        { id: "boundaries", label: qsTr("Boundary Conditions"), enabled: PhysicsSetup.hasSolver, why: qsTr("Choose a solver in the Physics tab first") },
        { id: "numerics", label: qsTr("Numerics"), enabled: PhysicsSetup.hasSolver, why: qsTr("Choose a solver in the Physics tab first") },
        { id: "run", label: qsTr("Run"), enabled: PhysicsSetup.hasSolver, why: qsTr("Choose a solver in the Physics tab first") },
        { id: "results", label: qsTr("Results"), enabled: false, why: qsTr("Not available yet") }
    ]
    readonly property var tools: {
        const icon = function(name) { return "../icons/" + name + ".svg" }
        const meshActions = function(generate, blocked) {
            return [
                { id: generate, label: qsTr("Generate"), icon: icon("tool-generate"), action: true, enabled: blocked === "" && !MeshWorkflow.busy && !root.meshImported },
                { id: "check-mesh", label: qsTr("Check"), icon: icon("tool-inspect"), action: true, enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy },
                { id: "delete-mesh", label: qsTr("Delete Mesh"), icon: icon("tool-delete"), action: true, enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy }
            ]
        }
        const snappy = !root.meshImported
        // An input is there when the chosen solver has a module for it
        const modules = PhysicsSetup.solverInfo.modules || []
        const uses = function(ids) { return ids.some(function(id) { return modules.indexOf(id) >= 0 }) }
        return {
            "physics": [
                { id: "solver", label: qsTr("Solver"), icon: icon("tool-solver"), enabled: true },
                { id: "fluid", label: qsTr("Fluid"), icon: icon("tool-fluid"), enabled: uses(["incompressibleFlow", "compressibleFlow"]) },
                { id: "turbulence", label: qsTr("Turbulence"), icon: icon("tool-turbulence"), enabled: uses(["turbulence"]) },
                { id: "rheology", label: qsTr("Viscosity"), icon: icon("tool-viscosity"), enabled: uses(["rheology"]) },
                { id: "energy", label: qsTr("Energy"), icon: icon("tool-energy"), enabled: uses(["energy", "solidEnergy"]) },
                { id: "gravity", label: qsTr("Gravity"), icon: icon("tool-gravity"), enabled: uses(["gravity"]) },
                { id: "phases", label: qsTr("Phases"), icon: icon("tool-phases"), enabled: uses(["vof", "driftFlux", "multiphaseEuler"]) },
                { id: "regions", label: qsTr("Regions"), icon: icon("tool-regions"), enabled: PhysicsSetup.solverInfo.family === "multiRegion" }
            ],
            "boundaries": [
                { id: "fields", label: qsTr("Fields"), icon: icon("tool-fields"), enabled: true }
            ],
            "numerics": [
                { id: "algorithm", label: qsTr("Algorithm"), icon: icon("tool-numerics"), enabled: true }
            ],
            "run": [
                { id: "steps", label: qsTr("Run Steps"), icon: icon("tool-run"), enabled: true }
            ],
            "geometry": [
                { id: "import-stl", label: qsTr("Import STL"), icon: icon("tool-import"), action: true, enabled: true },
                { id: "surfaces", label: qsTr("Surfaces"), icon: icon("tool-list"), enabled: true },
                { id: "fluid-domain", label: qsTr("Fluid Domain"), icon: icon("tool-extract"), enabled: true },
                { id: "split", label: qsTr("Split by Angle"), icon: icon("tool-split"), enabled: true },
                // Without a selection it shows where to make one
                { id: "create-patch", label: qsTr("Create Patch"), icon: icon("tool-patch"), action: true, enabled: !MeshWorkflow.busy },
                { id: "check", label: qsTr("Check"), icon: icon("tool-inspect"), enabled: true },
                { id: "clean", label: qsTr("Clean"), icon: icon("tool-clean"), enabled: true },
                { id: "subset", label: qsTr("Subset"), icon: icon("tool-subset"), enabled: true }
            ],
            "hexmesh": [
                { id: "domain", label: qsTr("Box Domain"), icon: icon("tool-domain"), enabled: true },
                { id: "sides", label: qsTr("Patches"), icon: icon("tool-sides"), enabled: true },
                { id: "quality", label: qsTr("Mesh Quality"), icon: icon("tool-quality"), enabled: true }
            ].concat(meshActions("generate-block", MeshWorkflow.blockedReason)),
            "mesh": [
                { id: "surface", label: qsTr("Surface"), icon: icon("tool-surface"), enabled: snappy },
                { id: "features", label: qsTr("Features"), icon: icon("tool-features"), enabled: snappy },
                { id: "location", label: qsTr("Location"), icon: icon("tool-location"), enabled: snappy },
                { id: "box", label: qsTr("Refine Box"), icon: icon("tool-box"), enabled: snappy },
                { id: "layers", label: qsTr("Layers"), icon: icon("patch-layers"), enabled: snappy },
                { id: "patches", label: qsTr("Patches"), icon: icon("patch-refinement"), enabled: snappy },
                { id: "run", label: qsTr("Processes"), icon: icon("tool-run"), enabled: snappy },
                { id: "import", label: qsTr("Import Mesh"), icon: icon("tool-fluent"), enabled: true },
                { id: "quality", label: qsTr("Mesh Quality"), icon: icon("tool-quality"), enabled: true }
            ].concat(meshActions("generate-snappy", MeshWorkflow.snappyBlockedReason)),
            "cfmesh": [
                { id: "cf-mesh", label: qsTr("Mesh"), icon: icon("tool-domain"), enabled: true },
                { id: "cf-refine", label: qsTr("Refinement"), icon: icon("patch-refinement"), enabled: true },
                { id: "cf-layers", label: qsTr("Boundary Layers"), icon: icon("patch-layers"), enabled: true },
                { id: "cf-anisotropic", label: qsTr("Anisotropic"), icon: icon("tool-box"), enabled: true },
                { id: "cf-cells", label: qsTr("Cell Retention"), icon: icon("tool-cells"), enabled: true },
                { id: "cf-patches", label: qsTr("Patches"), icon: icon("tool-sides"), enabled: true },
                { id: "cf-surfaces", label: qsTr("Surfaces"), icon: icon("tool-list"), enabled: true },
                { id: "cf-improve", label: qsTr("Improve"), icon: icon("tool-quality"), enabled: true },
                { id: "quality", label: qsTr("Mesh Quality"), icon: icon("tool-quality"), enabled: true }
            ].concat(meshActions("generate-cfmesh", MeshWorkflow.cfMeshBlockedReason))
        }
    }
    readonly property var allCommands: {
        var all = []
        for (const tab of tabs) {
            for (const tool of tools[tab.id] || [])
                all.push(Object.assign({ tab: tab.id, tabLabel: tab.label }, tool))
        }
        return all
    }
    function trigger(tab, tool) {
        if (tool.action)
            actionTriggered(tool.id)
        else
            toolSelected(tab, tool.id)
    }

    implicitHeight: 104

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 5
        spacing: 3

        RowLayout {
            Layout.fillWidth: true
            spacing: 3
            Repeater {
                model: root.tabs
                Rectangle {
                    id: tab
                    required property var modelData
                    readonly property bool selected: root.currentTab === modelData.id
                    Layout.preferredWidth: tabText.implicitWidth + 22
                    Layout.preferredHeight: 25
                    radius: 4
                    color: selected ? Style.accentBackground : tabHover.hovered && modelData.enabled ? Style.hoverColor : "transparent"
                    ToolTip.text: modelData.why || ""
                    ToolTip.visible: tabHover.hovered && !modelData.enabled && modelData.why !== undefined
                    ToolTip.delay: 300
                    Text {
                        id: tabText
                        anchors.centerIn: parent
                        text: tab.modelData.label
                        color: tab.selected ? Style.accentText : tab.modelData.enabled ? Style.white : Style.mutedText
                        opacity: tab.modelData.enabled ? 1 : 0.6
                        font.pixelSize: 11
                        font.bold: tab.selected
                    }
                    Rectangle {
                        visible: tab.selected
                        height: 2
                        color: Style.highlightColor
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                    }
                    HoverHandler { id: tabHover }
                    TapHandler {
                        enabled: tab.modelData.enabled
                        onTapped: root.tabSelected(tab.modelData.id)
                    }
                }
            }
            Item { Layout.fillWidth: true }
            RibbonSearch {
                Layout.preferredWidth: 190
                shortcutEnabled: root.searchEnabled
                commands: root.allCommands
                onChosen: function(command) { root.trigger(command.tab, command) }
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 4
            Repeater {
                model: root.tools[root.currentTab] || []
                RowLayout {
                    id: toolCell
                    required property var modelData
                    required property int index
                    readonly property var list: root.tools[root.currentTab] || []
                    // Sections come before the actions on the mesh tabs
                    readonly property bool firstAction: modelData.action === true && root.currentTab !== "geometry"
                                                        && index > 0 && list[index - 1].action !== true
                    spacing: 4
                    Rectangle {
                        visible: toolCell.firstAction
                        implicitWidth: 1
                        implicitHeight: 48
                        color: Style.handleColor
                    }
                    RibbonTool {
                        label: toolCell.modelData.label
                        iconSource: toolCell.modelData.icon
                        enabled: toolCell.modelData.enabled
                        active: toolCell.modelData.action !== true && root.currentTool === toolCell.modelData.id
                        onClicked: root.trigger(root.currentTab, toolCell.modelData)
                    }
                }
            }
            Item { Layout.fillWidth: true }
        }
    }
}
