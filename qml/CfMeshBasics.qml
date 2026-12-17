import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// cfMesh's mesh section: the method, the cell sizes, and the settings that act on the
// whole mesh and on how it is made
ColumnLayout {
    id: root

    readonly property var settings: MeshWorkflow.cfMesh

    spacing: 6

    // Only the methods the OpenFOAM in use ships
    function availableMethods() {
        return root.settings.options.methods.filter(function(name) { return ConfigManager.hasOpenFoamProgram(name) })
    }

    SectionTitle { title: qsTr("Mesher") }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Method")
        hint: qsTr("cartesianMesh: hexahedra and polyhedra from an octree. tetMesh: tetrahedra. pMesh: body-fitted polyhedra. All three read these settings")
        kind: "choice"
        value: root.settings.method
        choices: root.availableMethods()
        onEdited: function(text) { MeshWorkflow.setCfMeshField("method", text) }
    }
    CfMeshField {
        Layout.fillWidth: true
        label: root.settings.maxAutomatic ? qsTr("Largest cell · automatic") : qsTr("Largest cell · set by you")
        hint: qsTr("In metres. Automatic: a twentieth of the largest STL. Type a value to set it")
        kind: "number"
        value: root.settings.maxCellSize
        path: "maxCellSize"
        onEdited: function(number) { MeshWorkflow.setCfMeshField("maxCellSize", number) }
    }
    CfMeshField {
        Layout.fillWidth: true
        label: root.settings.boundaryAutomatic ? qsTr("At the surface · automatic") : qsTr("At the surface · set by you")
        hint: qsTr("In metres. The size of the cells on the surfaces. Automatic: half the largest cell")
        kind: "number"
        value: root.settings.boundaryCellSize
        path: "boundaryCellSize"
        onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryCellSize", number) }
    }
    AppButton {
        Layout.fillWidth: true
        text: qsTr("Automatic Sizes")
        enabled: !(root.settings.maxAutomatic && root.settings.boundaryAutomatic)
        onClicked: {
            MeshWorkflow.setCfMeshField("maxCellSize", 0)
            MeshWorkflow.setCfMeshField("boundaryCellSize", 0)
        }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Sizes in metres. Automatic: the largest cell is a 20th of the largest STL, and the cell at the surface half of that. Type a size to set it, or Automatic Sizes to go back. Halving a size makes about eight times the cells.")
    }

    AdvancedSection {
        CfMeshField {
            Layout.fillWidth: true
            label: qsTr("Thickness at the surface")
            hint: qsTr("Distance from the surface, in metres, within which the size at the surface applies. 0 is off")
            kind: "number"
            value: root.settings.boundaryCellSizeRefinementThickness
            path: "boundaryCellSizeRefinementThickness"
            onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryCellSizeRefinementThickness", number) }
        }
        CfMeshField {
            Layout.fillWidth: true
            label: qsTr("Smallest cell")
            hint: qsTr("Refines automatically where cells are larger than the features of the geometry, down to this size. 0 is off")
            kind: "number"
            value: root.settings.minCellSize
            path: "minCellSize"
            onEdited: function(number) { MeshWorkflow.setCfMeshField("minCellSize", number) }
        }
        CfMeshField {
            Layout.fillWidth: true
            label: qsTr("Enforce geometry constraints")
            hint: qsTr("Stops when a feature cannot be kept, and writes the points that had to move away from the geometry")
            kind: "bool"
            value: root.settings.enforceGeometryConstraints
            onEdited: function(checked) { MeshWorkflow.setCfMeshField("enforceGeometryConstraints", checked) }
        }
        CfMeshField {
            Layout.fillWidth: true
            visible: root.settings.method === "cartesianMesh"
            label: qsTr("Decompose polyhedra")
            hint: qsTr("Splits the polyhedra of the mesh into tetrahedra and pyramids (cartesianMesh only)")
            kind: "bool"
            value: root.settings.decomposePolyhedra
            onEdited: function(checked) { MeshWorkflow.setCfMeshField("decomposePolyhedra", checked) }
        }
        SectionTitle { title: qsTr("Workflow"); Layout.topMargin: 6 }
        CfMeshField {
            Layout.fillWidth: true
            label: qsTr("Stop after")
            hint: qsTr("Saves the mesh after this step and stops, to check it. The default runs every step")
            kind: "choice"
            value: root.settings.stopAfter
            choices: root.settings.options.stopPoints
            emptyLabel: qsTr("All steps")
            onEdited: function(text) { MeshWorkflow.setCfMeshField("stopAfter", text) }
        }
        CfMeshField {
            Layout.fillWidth: true
            label: qsTr("Restart from the saved mesh")
            hint: qsTr("Reads the mesh on disk, and carries on from its latest step")
            kind: "bool"
            value: root.settings.restartFromLatestStep
            onEdited: function(checked) { MeshWorkflow.setCfMeshField("restartFromLatestStep", checked) }
        }
    }
}
