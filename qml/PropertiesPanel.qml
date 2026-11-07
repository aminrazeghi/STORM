import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// The right panel: the settings of the tab's chosen section
FloatingPanel {
    id: root

    property string currentTab: "geometry"
    property string currentTool: "surfaces"
    property var vtkViewport: null
    property var chosen: ({})
    property var stlBounds: ({})
    readonly property alias actorModel: actorModel
    signal createPatchRequested()
    signal stlEditRequested(string kind, string id)
    readonly property alias snappyShowing: meshPanel.snappyShowing
    readonly property alias showLocationArrows: meshPanel.showLocationArrows
    function requestDeleteMesh() { meshPanel.requestDelete() }

    // The three mesh tabs share one panel, as the mesh they make is the same one
    readonly property bool showsMesh: currentTab === "mesh" || currentTab === "hexmesh" || currentTab === "cfmesh"
    // Only the block's tabs draw the block: cfMesh has none
    readonly property bool showsBlock: currentTab === "mesh" || currentTab === "hexmesh"

    readonly property var toolTitles: ({
        "surfaces": qsTr("Geometry"),
        "fluid-domain": qsTr("Fluid Domain"),
        "split": qsTr("Split by Angle"),
        "check": qsTr("Check STL"),
        "clean": qsTr("Clean STL"),
        "subset": qsTr("Subset STL"),
        "domain": qsTr("Box Domain"),
        "sides": qsTr("Domain Patches"),
        "quality": qsTr("Mesh Quality"),
        "surface": qsTr("Surface Refinement"),
        "features": qsTr("Feature Edges"),
        "location": qsTr("Location in Mesh"),
        "box": qsTr("Refinement Box"),
        "layers": qsTr("Boundary Layers"),
        "patches": qsTr("Patches"),
        "run": qsTr("Processes"),
        "import": qsTr("Import Mesh"),
        "solver": qsTr("Solver"),
        "fluid": qsTr("Fluid"),
        "turbulence": qsTr("Turbulence"),
        "rheology": qsTr("Viscosity"),
        "energy": qsTr("Energy"),
        "gravity": qsTr("Gravity"),
        "phases": qsTr("Phases"),
        "regions": qsTr("Regions"),
        "fields": qsTr("Fields"),
        "algorithm": qsTr("Algorithm"),
        "steps": qsTr("Run Steps"),
        "cf-mesh": qsTr("cfMesh Mesh"),
        "cf-refine": qsTr("Refinement"),
        "cf-layers": qsTr("Boundary Layers"),
        "cf-anisotropic": qsTr("Anisotropic Sources"),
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

    function updateActorList(ids) {
        var vis = {}
        var opacities = {}
        for (var i = 0; i < actorModel.count; i++) {
            vis[actorModel.get(i).actorId] = actorModel.get(i).visible
            opacities[actorModel.get(i).actorId] = actorModel.get(i).actorOpacity
        }
        actorModel.clear()
        for (var j = 0; j < ids.length; j++)
            actorModel.append({
                actorId: ids[j],
                visible: vis.hasOwnProperty(ids[j]) ? vis[ids[j]] : true,
                actorOpacity: opacities.hasOwnProperty(ids[j]) ? opacities[ids[j]] : 1
            })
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
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            Layout.topMargin: 8
            Text { text: qsTr("PROPERTIES"); color: Style.white; font.bold: true; font.pixelSize: 11 }
        }
        Text {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            Layout.topMargin: 6
            Layout.bottomMargin: 6
            text: root.toolTitles[root.currentTool] || ""
            color: Style.accentText
            font.pixelSize: 15
            font.bold: true
            elide: Text.ElideRight
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }

        GeometryPanel {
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
        PhysicsPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.currentTab === "physics"
            tool: root.currentTool
        }
        SolverSetupPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: ["boundaries", "numerics", "run"].indexOf(root.currentTab) >= 0
            tool: root.currentTool
        }
        MeshPanel {
            id: meshPanel
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.showsMesh
            onRenameStlRequested: function(id, newId) { root.renameStl(id, newId) }
            vtkViewport: root.vtkViewport
            active: root.showsMesh
            section: root.currentTab === "hexmesh" ? "hexmesh" : root.currentTab === "cfmesh" ? "cfmesh" : "mesh"
            tool: root.currentTool
        }
    }
}
