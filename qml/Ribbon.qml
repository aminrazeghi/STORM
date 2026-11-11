import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import PhysicsSetup
import Results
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
    signal methodChosen(string method)

    readonly property var tabs: [
        { id: "geometry", label: qsTr("Geometry"), enabled: true },
        { id: "mesh", label: qsTr("Meshing"), enabled: true },
        { id: "physics", label: qsTr("Physics"), enabled: ProjectManager.hasCase, why: qsTr("Open a project first") },
        // The solver decides what these hold
        { id: "boundaries", label: qsTr("Boundary Conditions"), enabled: PhysicsSetup.hasSolver, why: qsTr("Choose a solver in the Physics tab first") },
        { id: "numerics", label: qsTr("Numerics"), enabled: PhysicsSetup.hasSolver, why: qsTr("Choose a solver in the Physics tab first") },
        { id: "run", label: qsTr("Run"), enabled: PhysicsSetup.hasSolver, why: qsTr("Choose a solver in the Physics tab first") },
        { id: "results", label: qsTr("Postprocessing"), enabled: PhysicsSetup.hasSolver, why: qsTr("Choose a solver in the Physics tab first") }
    ]
    readonly property var tools: {
        const icon = function(name) { return "../icons/" + name + ".svg" }
        // An input is there when the chosen solver has a module for it
        const modules = PhysicsSetup.solverInfo.modules || []
        const uses = function(ids) { return ids.some(function(id) { return modules.indexOf(id) >= 0 }) }
        return {
            "physics": [
                { id: "solver", label: qsTr("Solver"), icon: icon("tool-solver"), enabled: true },
                { id: "turbulence", label: qsTr("Turbulence"), icon: icon("tool-turbulence"), enabled: uses(["turbulence"]) },
                { id: "transport", label: qsTr("Transport Properties"), icon: icon("tool-viscosity"), enabled: uses(["incompressibleFlow", "compressibleFlow", "solidEnergy", "rheology"]) },
                { id: "gravity", label: qsTr("Gravity"), icon: icon("tool-gravity"), enabled: uses(["gravity"]) },
                { id: "operating", label: qsTr("Operating"), icon: icon("tool-location"), enabled: uses(["incompressibleFlow", "compressibleFlow"]) },
                { id: "phases", label: qsTr("Phases"), icon: icon("tool-phases"), enabled: uses(["vof", "driftFlux", "multiphaseEuler"]) },
                { id: "energy", label: qsTr("Energy"), icon: icon("tool-energy"), enabled: uses(["energy", "solidEnergy"]) },
                { id: "regions", label: qsTr("Regions"), icon: icon("tool-regions"), enabled: PhysicsSetup.solverInfo.family === "multiRegion" }
            ],
            "boundaries": [
                { id: "patches", label: qsTr("Patches"), icon: icon("tool-patch"), enabled: true },
                { id: "initial", label: qsTr("Initial Conditions"), icon: icon("tool-fields"), enabled: true }
            ],
            "numerics": [
                { id: "discretization", label: qsTr("Discretization"), icon: icon("tool-numerics"), enabled: true },
                { id: "solution", label: qsTr("Solution"), icon: icon("tool-solver"), enabled: true },
                { id: "relaxation", label: qsTr("Relaxation"), icon: icon("tool-turbulence"), enabled: true },
                { id: "advanced", label: qsTr("Advanced"), icon: icon("tool-list"), enabled: true }
            ],
            "run": [
                { id: "controls", label: qsTr("Controls"), icon: icon("tool-numerics"), enabled: true },
                { id: "monitors", label: qsTr("Monitors"), icon: icon("tool-location"), enabled: true, separatorBefore: true },
                { id: "run", label: qsTr("Run"), icon: icon("tool-run"), enabled: true, separatorBefore: true }
            ],
            "results": [
                { id: "fields", label: qsTr("Fields"), icon: icon("tool-fields"), enabled: true },
                { id: "contour", label: qsTr("Contour"), icon: icon("tool-surface"), enabled: true },
                { id: "slice", label: qsTr("Slice"), icon: icon("tool-split"), enabled: true },
                { id: "streamlines", label: qsTr("Streamlines"), icon: icon("tool-features"), enabled: true },
                { id: "paraview", label: qsTr("Open in ParaView"), icon: icon("tool-inspect"), action: true, enabled: Results.paraviewProblem === "",
                  why: Results.paraviewProblem, separatorBefore: true }
            ],
            "geometry": [
                { id: "import-stl", label: qsTr("Import Geometry"), icon: icon("tool-import"), action: true, enabled: true },
                { id: "surfaces", label: qsTr("Surfaces"), icon: icon("tool-list"), enabled: true },
                { id: "fluid-domain", label: qsTr("Fluid Domain"), icon: icon("tool-extract"), enabled: true },
                { id: "split", label: qsTr("Split by Angle"), icon: icon("tool-split"), enabled: true },
                // Without a selection it shows where to make one
                { id: "create-patch", label: qsTr("Create Patch"), icon: icon("tool-patch"), action: true, enabled: !MeshWorkflow.busy },
                { id: "check", label: qsTr("Check"), icon: icon("tool-inspect"), enabled: true },
                { id: "clean", label: qsTr("Clean"), icon: icon("tool-clean"), enabled: true },
                { id: "subset", label: qsTr("Subset"), icon: icon("tool-subset"), enabled: true }
            ],
            // The method, the actions every method shares, then the method's own sections
            "mesh": [
                { id: "method", kind: "method", label: qsTr("Method"), enabled: ProjectManager.hasCase },
                { id: "import", label: qsTr("Import Mesh"), icon: icon("tool-fluent"), enabled: true, separatorBefore: true },
                { id: "generate", label: qsTr("Generate"), icon: icon("tool-generate"), action: true,
                  enabled: MeshWorkflow.meshingBlockedReason === "" && !MeshWorkflow.busy && !root.meshImported },
                { id: "check-mesh", label: qsTr("Check"), icon: icon("tool-inspect"), action: true, enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy },
                { id: "delete-mesh", label: qsTr("Delete Mesh"), icon: icon("tool-delete"), action: true, enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy }
            ].concat(MeshWorkflow.meshingTools.map(function(tool, index) {
                return Object.assign({}, tool, { icon: icon(tool.icon), separatorBefore: index === 0 })
            }))
        }
    }
    readonly property var allCommands: {
        var all = []
        for (const tab of tabs) {
            for (const tool of tools[tab.id] || []) {
                if (tool.kind === "method") {
                    // One command per other method
                    for (const method of MeshWorkflow.meshingMethods)
                        all.push({ tab: tab.id, tabLabel: tab.label, kind: "method", method: method.id,
                                   label: qsTr("Method: %1").arg(method.label),
                                   enabled: tool.enabled && method.available && method.id !== MeshWorkflow.meshingMethod })
                } else {
                    all.push(Object.assign({ tab: tab.id, tabLabel: tab.label }, tool))
                }
            }
        }
        return all
    }
    function trigger(tab, tool) {
        if (tool.kind === "method")
            methodChosen(tool.method)
        else if (tool.action)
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

        // Scrolls sideways when the window is too narrow for the tab's tools
        Flickable {
            id: toolStrip
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: toolRow.implicitWidth
            contentHeight: height
            interactive: contentWidth > width
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.horizontal: ScrollBar {
                policy: toolStrip.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
            }
            WheelHandler {
                enabled: toolStrip.interactive
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: function(event) {
                    const delta = event.angleDelta.y !== 0 ? event.angleDelta.y : event.angleDelta.x
                    toolStrip.contentX = Math.max(0, Math.min(toolStrip.contentWidth - toolStrip.width, toolStrip.contentX - delta / 2))
                }
            }
            Connections {
                target: root
                function onCurrentTabChanged() { toolStrip.contentX = 0 }
            }

            RowLayout {
                id: toolRow
                height: toolStrip.height
                spacing: 4
                Repeater {
                    model: root.tools[root.currentTab] || []
                    RowLayout {
                        id: toolCell
                        required property var modelData
                        spacing: 4
                        Rectangle {
                            visible: toolCell.modelData.separatorBefore === true
                            implicitWidth: 1
                            implicitHeight: 48
                            color: Style.handleColor
                        }
                        MeshMethodButton {
                            visible: toolCell.modelData.kind === "method"
                            enabled: toolCell.modelData.enabled
                            method: MeshWorkflow.meshingMethod
                            methods: MeshWorkflow.meshingMethods
                            onChosen: function(method) { root.methodChosen(method) }
                        }
                        RibbonTool {
                            visible: toolCell.modelData.kind !== "method"
                            label: toolCell.modelData.label
                            iconSource: toolCell.modelData.icon || ""
                            enabled: toolCell.modelData.enabled
                            active: toolCell.modelData.action !== true && root.currentTool === toolCell.modelData.id
                            onClicked: root.trigger(root.currentTab, toolCell.modelData)
                        }
                    }
                }
            }
        }
    }
}
