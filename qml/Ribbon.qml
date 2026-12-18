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
    property bool graphsShown: true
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
        const parameters = root.parametersTool(icon)
        return {
            "physics": [
                { id: "solver", label: qsTr("Solver"), icon: icon("tool-solver"), enabled: true },
                { id: "turbulence", label: qsTr("Turbulence"), icon: icon("tool-turbulence"), enabled: uses(["turbulence"]) },
                { id: "transport", label: qsTr("Transport Properties"), icon: icon("tool-viscosity"), enabled: uses(["incompressibleFlow", "compressibleFlow", "solidEnergy", "rheology"]) },
                { id: "gravity", label: qsTr("Gravity"), icon: icon("tool-gravity"), enabled: uses(["gravity"]) },
                { id: "operating", label: qsTr("Operating"), icon: icon("tool-location"), enabled: uses(["incompressibleFlow", "compressibleFlow"]) },
                { id: "phases", label: qsTr("Phases"), icon: icon("tool-phases"), enabled: uses(["vof", "driftFlux", "multiphaseEuler"]) },
                { id: "energy", label: qsTr("Energy"), icon: icon("tool-energy"), enabled: uses(["energy", "solidEnergy"]) },
                { id: "heat-sources", label: qsTr("Heat Sources"), icon: icon("tool-heat"), enabled: uses(["energy", "solidThermo"]),
                  hint: qsTr("Heat released inside a region's volume, such as a chip's power") },
                { id: "regions", label: qsTr("Regions"), icon: icon("tool-regions"), enabled: PhysicsSetup.solverInfo.family === "multiRegion" },
                parameters
            ],
            "boundaries": [
                { id: "patches", label: qsTr("Patches"), icon: icon("tool-patch"), enabled: true },
                { id: "initial", label: qsTr("Initial Conditions"), icon: icon("tool-fields"), enabled: true },
                parameters
            ],
            "numerics": [
                { id: "discretization", label: qsTr("Discretization"), icon: icon("tool-numerics"), enabled: true },
                { id: "solution", label: qsTr("Solution"), icon: icon("tool-solver"), enabled: true },
                { id: "relaxation", label: qsTr("Relaxation"), icon: icon("tool-turbulence"), enabled: true },
                { id: "advanced", label: qsTr("Advanced"), icon: icon("tool-list"), enabled: true },
                parameters
            ],
            "run": [
                { id: "controls", label: qsTr("Controls"), icon: icon("tool-numerics"), enabled: true },
                { id: "monitors", label: qsTr("Monitors"), icon: icon("tool-location"), enabled: true, separatorBefore: true },
                { id: "run", label: qsTr("Run"), icon: icon("tool-run"), enabled: true, separatorBefore: true },
                { id: "monitor-graphs", label: root.graphsShown ? qsTr("Hide Graphs") : qsTr("Show Graphs"), icon: icon("tool-graphs"),
                  action: true, enabled: true, separatorBefore: true },
                parameters
            ],
            "results": [
                { id: "fields", label: qsTr("Fields"), icon: icon("tool-fields"), enabled: true },
                { id: "isosurfaces", label: qsTr("Isosurfaces"), icon: icon("tool-surface"), enabled: true },
                { id: "contour", label: qsTr("Contour"), icon: icon("tool-split"), enabled: true },
                { id: "streamlines", label: qsTr("Streamlines"), icon: icon("tool-features"), enabled: true },
                { id: "display", label: qsTr("Colours & Legend"), icon: icon("tool-legend"), enabled: true, separatorBefore: true,
                  hint: qsTr("The solid colour, the colour map and its levels, and where the legend goes") },
                { id: "paraview", label: qsTr("Open in ParaView"), icon: icon("tool-inspect"), action: true, enabled: Results.paraviewProblem === "",
                  why: Results.paraviewProblem, separatorBefore: true }
            ],
            "geometry": [
                { id: "import-stl", label: qsTr("Import Geometry"), icon: icon("tool-import"), action: true, enabled: true },
                { id: "surfaces", label: qsTr("Parts"), icon: icon("tool-list"), enabled: true,
                  hint: qsTr("The project's geometry, STEP parts and STLs: each one's settings, its bodies, and its patches") },
                { id: "fluid-domain", label: qsTr("Fluid Domain"), icon: icon("tool-extract"), enabled: true },
                { id: "split", label: qsTr("Split by Angle"), icon: icon("tool-split"), enabled: true },
                { id: "split-plane", label: qsTr("Split by Plane"), icon: icon("tool-plane"), enabled: true },
                // Without a selection it shows where to make one
                { id: "create-patch", label: qsTr("Create Patch"), icon: icon("tool-patch"), action: true, enabled: !MeshWorkflow.busy },
                { id: "check", label: qsTr("Check"), icon: icon("tool-inspect"), enabled: true },
                { id: "clean", label: qsTr("Clean"), icon: icon("tool-clean"), enabled: true },
                { id: "subset", label: qsTr("Subset"), icon: icon("tool-subset"), enabled: true }
            ],
            "mesh": root.meshTools(icon)
        }
    }
    // The project's parameters, in every tab whose settings they can give
    function parametersTool(icon) {
        return { id: "parameters", label: qsTr("Parameters"), icon: icon("tool-parameters"), action: true, enabled: true,
                 separatorBefore: true, caption: qsTr("Configure"),
                 hint: qsTr("Named values and expressions that give the project's settings (Ctrl+E)") }
    }
    // Meshing reads as a workflow: the method, the mesh's actions (Generate Mesh the main
    // one), then the method's sections, numbered in their order, the optional ones, and
    // the advanced ones. Each group's first tool carries its caption.
    function meshTools(icon) {
        const own = MeshWorkflow.meshingTools.map(function(tool) {
            return Object.assign({}, tool, { icon: icon(tool.icon), hint: tool.summary,
                                             badge: tool.step > 0 ? String(tool.step) : "" })
        })
        const inGroup = function(group) { return own.filter(function(tool) { return tool.group === group }) }
        const busy = MeshWorkflow.busy
        const working = busy && MeshWorkflow.stepLabel !== ""
        const cfMesh = MeshWorkflow.meshingMethod === "cfMesh"
        const generateHint = MeshWorkflow.meshingBlockedReason !== ""
            ? MeshWorkflow.meshingBlockedReason
            : cfMesh ? qsTr("Runs %1 on the closed surfaces, then checkMesh.").arg(MeshWorkflow.cfMesh.method)
                     : qsTr("Runs blockMesh for the background mesh, then snappyHexMesh (refine, snap%1), then checkMesh.")
                       .arg(MeshWorkflow.snappy.usesLayers ? qsTr(", add layers") : "")
        const groups = [
            { caption: qsTr("Method"), tools: [
                { id: "method", kind: "method", label: qsTr("Method"), enabled: ProjectManager.hasCase },
                { id: "overview", label: qsTr("Overview"), icon: icon("tool-list"), enabled: ProjectManager.hasCase,
                  hint: qsTr("What the method needs, what is ready, and the order of its sections") }
            ] },
            { caption: qsTr("Mesh"), tools: [
                { id: "generate", label: working ? MeshWorkflow.stepLabel : qsTr("Generate Mesh"), icon: icon("tool-generate"),
                  action: true, primary: true, busy: busy, hint: working ? "" : generateHint,
                  badge: working && MeshWorkflow.stepsLeft > 0 ? "+" + MeshWorkflow.stepsLeft : "",
                  enabled: MeshWorkflow.meshingBlockedReason === "" && !busy && !root.meshImported },
                { id: "check-mesh", label: qsTr("Check Mesh"), icon: icon("tool-inspect"), action: true,
                  enabled: MeshWorkflow.hasMesh && !busy, hint: qsTr("Runs checkMesh on the mesh in the case and shows its report") }
            ].concat(inGroup("build").filter(function(tool) { return tool.id === "quality" }))
             .concat(inGroup("build").filter(function(tool) { return tool.id !== "quality" })).concat([
                { id: "delete-mesh", label: qsTr("Delete Mesh"), icon: icon("tool-delete"), action: true,
                  enabled: MeshWorkflow.hasMesh && !busy, hint: qsTr("Deletes the mesh from the case; the settings stay") },
                { id: "import", label: qsTr("Import Mesh"), icon: icon("tool-fluent"), enabled: true,
                  hint: qsTr("Uses a mesh made elsewhere instead of generating one: a blockMeshDict, Fluent, Gmsh, STAR-CD, ANSYS, and more") }
            ]) },
            { caption: qsTr("Set Up"), tools: inGroup("setup") },
            { caption: qsTr("Optional"), tools: inGroup("optional") },
            { caption: qsTr("Advanced"), tools: inGroup("advanced") }
        ]
        var list = []
        for (const group of groups) {
            group.tools.forEach(function(tool, index) {
                list.push(index > 0 ? tool : Object.assign({}, tool, { caption: group.caption, separatorBefore: list.length > 0 }))
            })
        }
        if (ProjectManager.hasCase)
            list.push(root.parametersTool(icon))
        return list
    }
    readonly property var allCommands: {
        var all = []
        var once = {}
        for (const tab of tabs) {
            for (const tool of tools[tab.id] || []) {
                // An action in several tabs is one command
                if (tool.action && tool.id === "parameters") {
                    if (once[tool.id])
                        continue
                    once[tool.id] = true
                }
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
                            Layout.alignment: Qt.AlignTop
                            implicitWidth: 1
                            implicitHeight: toolStrip.height - 2
                            color: Style.handleColor
                        }
                        Item {
                            Layout.alignment: Qt.AlignTop
                            implicitWidth: toolCell.modelData.kind === "method" ? methodButton.implicitWidth : tool.implicitWidth
                            implicitHeight: toolStrip.height
                            MeshMethodButton {
                                id: methodButton
                                visible: toolCell.modelData.kind === "method"
                                enabled: toolCell.modelData.enabled
                                method: MeshWorkflow.meshingMethod
                                methods: MeshWorkflow.meshingMethods
                                onChosen: function(method) { root.methodChosen(method) }
                            }
                            RibbonTool {
                                id: tool
                                visible: toolCell.modelData.kind !== "method"
                                label: toolCell.modelData.label
                                iconSource: toolCell.modelData.icon || ""
                                hint: toolCell.modelData.hint || ""
                                badge: toolCell.modelData.badge || ""
                                primary: toolCell.modelData.primary === true
                                busy: toolCell.modelData.busy === true
                                enabled: toolCell.modelData.enabled
                                active: toolCell.modelData.action !== true && root.currentTool === toolCell.modelData.id
                                onClicked: root.trigger(root.currentTab, toolCell.modelData)
                            }
                            // The group's name, under its first tool
                            Text {
                                visible: toolCell.modelData.caption !== undefined
                                anchors.left: parent.left
                                anchors.leftMargin: 2
                                anchors.bottom: parent.bottom
                                text: toolCell.modelData.caption || ""
                                color: Style.mutedText
                                font.pixelSize: 9
                                font.letterSpacing: 0.5
                                font.capitalization: Font.AllUppercase
                            }
                        }
                    }
                }
            }
        }
    }
}
