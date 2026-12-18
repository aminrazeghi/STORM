import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import AppConfig
import MeshWorkflow
import "."

// Beside the project tree, over the view: the settings of the tab's chosen section, as
// tall as they are up to the room there is (Main.qml), and collapsible to its header
FloatingPanel {
    id: root

    property bool collapsed: false
    // The height the section wants, with the header; collapsed, the header's
    readonly property real wantedHeight: (collapsed ? header.implicitHeight : layout.implicitHeight) + 2
    // Choosing a section shows it
    onCurrentToolChanged: collapsed = false

    property string currentTab: "geometry"
    property string currentTool: "surfaces"
    property var vtkViewport: null
    property var chosen: ({})
    // Whether the Run tab's monitor graphs show
    property bool graphsShown: true
    property var stlBounds: ({})
    property var meshInfo: null
    readonly property alias actorModel: actorModel
    signal createPatchRequested()
    signal stlEditRequested(string kind, string id)
    signal toolRequested(string tab, string tool)
    signal actionRequested(string action)
    readonly property alias snappyShowing: meshPanel.snappyShowing
    readonly property alias showLocationArrows: meshPanel.showLocationArrows
    function requestDeleteMesh() { meshPanel.requestDelete() }

    readonly property bool showsMesh: currentTab === "mesh"
    // Only snappyHexMesh has the block: cfMesh's cells fill the surfaces' bounds
    readonly property bool showsBlock: showsMesh && MeshWorkflow.meshingMethod === "snappyHexMesh"

    // The section's title: the Run tab's run is not snappyHexMesh's steps
    // and Boundary Conditions' patches are not meshing's
    readonly property string title: currentTab === "run" && currentTool === "run" ? qsTr("Run")
                                    : currentTab === "boundaries" && currentTool === "patches" ? qsTr("Patches")
                                    : toolTitles[currentTool] || ""
    readonly property var toolTitles: ({
        "surfaces": qsTr("Geometry"),
        "fluid-domain": qsTr("Fluid Domain"),
        "split": qsTr("Split by Angle"),
        "split-plane": qsTr("Split by Plane"),
        "check": qsTr("Check STL"),
        "clean": qsTr("Clean STL"),
        "subset": qsTr("Subset STL"),
        "overview": qsTr("Meshing"),
        "background": qsTr("Background Mesh"),
        "quality": qsTr("Mesh Quality"),
        "features": qsTr("Feature Edges"),
        "location": qsTr("Point in the Fluid"),
        "box": qsTr("Refinement Box"),
        "patches": qsTr("Patches and Layers"),
        "run": qsTr("Step-by-Step Meshing"),
        "import": qsTr("Import Mesh"),
        "solver": qsTr("Solver"),
        "fluid": qsTr("Fluid"),
        "turbulence": qsTr("Turbulence"),
        "rheology": qsTr("Viscosity"),
        "energy": qsTr("Energy"),
        "heat-sources": qsTr("Heat Sources"),
        "gravity": qsTr("Gravity"),
        "phases": qsTr("Phases"),
        "regions": qsTr("Regions"),
        "transport": qsTr("Transport Properties"),
        "operating": qsTr("Operating Conditions"),
        "initial": qsTr("Initial Conditions"),
        "discretization": qsTr("Discretization"),
        "solution": qsTr("Solution"),
        "relaxation": qsTr("Relaxation"),
        "advanced": qsTr("Advanced Numerics"),
        "controls": qsTr("Run Controls"),
        "fields": qsTr("Fields"),
        "contour": qsTr("Contour"),
        "isosurfaces": qsTr("Isosurfaces"),
        "streamlines": qsTr("Streamlines"),
        "display": qsTr("Colours & Legend"),
        "monitors": qsTr("Monitors"),
        "cf-mesh": qsTr("Mesh Type and Size"),
        "cf-refine": qsTr("Refinement"),
        "cf-layers": qsTr("Boundary Layers"),
        "cf-anisotropic": qsTr("Stretched Cells"),
        "cf-cells": qsTr("Cell Retention"),
        "cf-patches": qsTr("Patch Names and Types"),
        "cf-surfaces": qsTr("Surfaces"),
        "cf-improve": qsTr("Improve Mesh")
    })

    ListModel { id: actorModel }

    function renameStl(id, newId) {
        if (!MeshWorkflow.renameStl(id, newId))
            return
        // Before the viewport's list arrives, so the row keeps its state
        for (var i = 0; i < actorModel.count; i++) {
            if (actorModel.get(i).actorId === id)
                actorModel.setProperty(i, "actorId", newId)
        }
        if (root.vtkViewport)
            root.vtkViewport.renameActor(id, newId)
    }

    // STLs a mesh hid by unticking them, ticked again when the geometry is wanted back;
    // and those it hid before the view had read them
    property var hiddenByMesh: []
    property var hideOnArrival: []
    function rowOfStl(id) {
        for (var i = 0; i < actorModel.count; i++) {
            if (actorModel.get(i).actorId === id)
                return i
        }
        return -1
    }
    function setStlShown(row, shown) {
        actorModel.setProperty(row, "visible", shown)
        if (root.vtkViewport)
            root.vtkViewport.setActorVisible(actorModel.get(row).actorId, shown)
    }
    function hideStlsForMesh(ids) {
        const hidden = hiddenByMesh.slice()
        const later = []
        for (const id of ids) {
            const row = rowOfStl(id)
            if (row < 0) {
                later.push(id)
            } else if (actorModel.get(row).visible) {
                setStlShown(row, false)
                hidden.push(id)
            }
        }
        hiddenByMesh = hidden
        hideOnArrival = later
    }
    function showStlsHiddenByMesh() {
        for (const id of hiddenByMesh) {
            const row = rowOfStl(id)
            if (row >= 0)
                setStlShown(row, true)
        }
        hiddenByMesh = []
        hideOnArrival = []
    }

    // Each STL's suppression when last seen: suppressing one hides it, unsuppressing shows it
    property var knownSuppression: ({})
    Connections {
        target: ProjectManager
        function onSuppressionChanged() {
            const known = Object.assign({}, root.knownSuppression)
            for (var i = 0; i < actorModel.count; i++) {
                const id = actorModel.get(i).actorId
                const suppressed = ProjectManager.suppressed.indexOf(id) >= 0
                if (known.hasOwnProperty(id) && known[id] !== suppressed)
                    root.setStlShown(i, !suppressed)
                known[id] = suppressed
            }
            root.knownSuppression = known
        }
    }

    function updateActorList(ids) {
        var vis = {}
        var opacities = {}
        for (var i = 0; i < actorModel.count; i++) {
            vis[actorModel.get(i).actorId] = actorModel.get(i).visible
            opacities[actorModel.get(i).actorId] = actorModel.get(i).actorOpacity
        }
        actorModel.clear()
        const known = {}
        for (var j = 0; j < ids.length; j++) {
            const suppressed = ProjectManager.suppressed.indexOf(ids[j]) >= 0
            known[ids[j]] = suppressed
            // A suppressed STL arrives hidden
            if (!vis.hasOwnProperty(ids[j]) && suppressed && root.vtkViewport)
                root.vtkViewport.setActorVisible(ids[j], false)
            const later = !vis.hasOwnProperty(ids[j]) && !suppressed && hideOnArrival.indexOf(ids[j]) >= 0
            actorModel.append({
                actorId: ids[j],
                visible: later || (!vis.hasOwnProperty(ids[j]) && suppressed) ? false : vis.hasOwnProperty(ids[j]) ? vis[ids[j]] : true,
                actorOpacity: opacities.hasOwnProperty(ids[j]) ? opacities[ids[j]] : 1
            })
            if (later) {
                if (root.vtkViewport)
                    root.vtkViewport.setActorVisible(ids[j], false)
                hideOnArrival = hideOnArrival.filter(function(id) { return id !== ids[j] })
                hiddenByMesh = hiddenByMesh.concat([ids[j]])
            }
        }
        knownSuppression = known
    }

    // Not in onCurrentTabChanged, which runs before this has followed the tab
    onShowsBlockChanged: {
        if (root.vtkViewport)
            root.vtkViewport.setBlockPreviewVisible(showsBlock)
    }

    readonly property bool showsGeometry: currentTab === "geometry"
    function updatePartSelection() {
        if (!root.vtkViewport)
            return
        // Also while a cfMesh patch is picked in the view
        const picking = MeshWorkflow.cfMeshPickTarget !== ""
        root.vtkViewport.setPartSelectionEnabled(showsGeometry || picking)
        // Its surfaces are what this tab selects, and a snappy mesh hides them; a picked
        // cfMesh patch needs them shown too
        if (showsGeometry || picking) {
            root.vtkViewport.setGeometryVisible(true)
            root.showStlsHiddenByMesh()
            // A solid mesh's outer patches would cover them
            if (root.vtkViewport.meshStyle === "solid" || root.vtkViewport.meshStyle === "shaded")
                root.vtkViewport.setMeshStyle("transparent")
        }
    }
    onShowsGeometryChanged: updatePartSelection()
    Connections {
        target: MeshWorkflow
        function onCfMeshPickChanged() { root.updatePartSelection() }
    }
    // A pick belongs to the section that asked for it: leaving the tab ends it
    onCurrentTabChanged: MeshWorkflow.setCfMeshPickTarget("")
    onVtkViewportChanged: {
        updatePartSelection()
        if (root.vtkViewport)
            root.vtkViewport.requestActorList()
    }

    ColumnLayout {
        id: layout
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0

        ColumnLayout {
            id: header
            Layout.fillWidth: true
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.rightMargin: 4
                Layout.topMargin: 4
                Text { text: qsTr("PROPERTIES"); color: Style.white; font.bold: true; font.pixelSize: 11 }
                Item { Layout.fillWidth: true }
                ToolButton {
                    implicitWidth: 26
                    implicitHeight: 24
                    text: root.collapsed ? "▸" : "▾"
                    font.pixelSize: 14
                    palette.buttonText: Style.textColor
                    ToolTip.visible: hovered
                    ToolTip.delay: 600
                    ToolTip.text: root.collapsed ? qsTr("Expand") : qsTr("Collapse")
                    onClicked: root.collapsed = !root.collapsed
                }
            }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.rightMargin: 10
                Layout.bottomMargin: 6
                text: root.title
                color: Style.accentText
                font.pixelSize: 15
                font.bold: true
                elide: Text.ElideRight
            }
            TapHandler { onDoubleTapped: root.collapsed = !root.collapsed }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !root.collapsed
            spacing: 0

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }

            GeometryPanel {
                id: geometryPanel
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.showsGeometry
                chosen: root.chosen
                actorModel: actorModel
                viewport: root.vtkViewport
                bounds: root.stlBounds
                tool: root.currentTool
                onCreatePatchRequested: root.createPatchRequested()
                onStlEditRequested: function(kind, id) { root.stlEditRequested(kind, id) }
            }
            // Which region the setup panels show, in a case of several (conjugate heat transfer);
            // Run's Monitors too, as each monitor belongs to a region
            UnitButtonRow {
                Layout.fillWidth: true
                Layout.margins: 8
                visible: PhysicsSetup.regions.length > 1
                         && (["physics", "boundaries", "numerics"].indexOf(root.currentTab) >= 0
                             || (root.currentTab === "run" && root.currentTool === "monitors"))
                units: PhysicsSetup.regions.map(function(region) { return { id: region.name, label: region.name } })
                current: PhysicsSetup.currentRegion
                onChosen: function(id) { PhysicsSetup.currentRegion = id }
            }
            PhysicsPanel {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.currentTab === "physics"
                tool: root.currentTool
            }
            BoundaryPanel {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.currentTab === "boundaries"
                active: root.currentTab === "boundaries"
                viewport: root.vtkViewport
                meshBounds: root.meshInfo && root.meshInfo.bounds ? root.meshInfo.bounds : [0, 1, 0, 1, 0, 1]
                tool: root.currentTool
                treePatch: root.chosen.kind === "bcPatch" ? root.chosen.id : ""
            }
            NumericsPanel {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.currentTab === "numerics"
                tool: root.currentTool
            }
            RunPanel {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.currentTab === "run"
                tool: root.currentTool
                graphsShown: root.graphsShown
                focusMonitor: root.chosen.kind === "section" && root.chosen.tool === "monitors" ? (root.chosen.monitor || "") : ""
                onGraphsToggled: root.actionRequested("monitor-graphs")
            }
            ResultsPanel {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.currentTab === "results"
                active: root.currentTab === "results"
                tool: root.currentTool
                viewport: root.vtkViewport
                meshInfo: root.meshInfo
            }
            MeshPanel {
                id: meshPanel
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.showsMesh
                onRenameStlRequested: function(id, newId) { root.renameStl(id, newId) }
                onToolRequested: function(tab, tool) { root.toolRequested(tab, tool) }
                onActionRequested: function(action) { root.actionRequested(action) }
                vtkViewport: root.vtkViewport
                active: root.showsMesh
                tool: root.currentTool
            }
        }
    }
}
