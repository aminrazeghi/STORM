import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// improveMeshQuality's options, and the limits cfMesh checks a mesh against
ColumnLayout {
    id: root

    readonly property var settings: MeshWorkflow.cfMesh
    readonly property var improve: settings.improve

    spacing: 6

    SectionTitle { title: qsTr("Improve mesh") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: MeshWorkflow.hasMesh
              ? qsTr("Runs improveMeshQuality with these options, then checkMesh.")
              : qsTr("There is no mesh to improve yet: Generate Mesh first. This acts on a mesh already made, not on the settings.")
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Loops")
        hint: qsTr("-nLoops. The default is 10")
        kind: "integer"
        value: root.improve.nLoops
        path: "improve.nLoops"
        onEdited: function(number) { MeshWorkflow.setCfMeshField("improve.nLoops", number) }
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Iterations")
        hint: qsTr("-nIterations. The default is 50")
        kind: "integer"
        value: root.improve.nIterations
        path: "improve.nIterations"
        onEdited: function(number) { MeshWorkflow.setCfMeshField("improve.nIterations", number) }
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Surface iterations")
        hint: qsTr("-nSurfaceIterations. The default is 2")
        kind: "integer"
        value: root.improve.nSurfaceIterations
        path: "improve.nSurfaceIterations"
        onEdited: function(number) { MeshWorkflow.setCfMeshField("improve.nSurfaceIterations", number) }
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Quality threshold")
        hint: qsTr("-qualityThreshold. The default is 0.1")
        kind: "number"
        value: root.improve.qualityThreshold
        path: "improve.qualityThreshold"
        onEdited: function(number) { MeshWorkflow.setCfMeshField("improve.qualityThreshold", number) }
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Constrained cell set")
        hint: qsTr("-constrainedCellsSet: a cell set whose cells stay where they are. Empty: none")
        kind: "text"
        value: root.improve.constrainedCellsSet
        onEdited: function(text) { MeshWorkflow.setCfMeshField("improve.constrainedCellsSet", text) }
    }
    AppButton {
        Layout.fillWidth: true
        primary: true
        text: qsTr("Improve Mesh")
        enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy && !MeshWorkflow.importedMesh.file
        onClicked: MeshWorkflow.improveCfMesh()
    }

    SectionTitle { title: qsTr("Quality limits") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("The limits a mesh is checked against when it is made. 0 is cfMesh's default.")
    }
    Repeater {
        model: root.settings.options.qualityKeywords
        delegate: CfMeshField {
            required property string modelData
            Layout.fillWidth: true
            label: modelData
            kind: "number"
            value: root.settings.qualityLimits[modelData]
            path: "qualityLimits." + modelData
            onEdited: function(number) { MeshWorkflow.setCfMeshField("qualityLimits." + modelData, number) }
        }
    }
}
