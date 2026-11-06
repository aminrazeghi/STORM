import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// cfMesh's boundary layers: how many, how thick, on which patches, and how they are
// optimised
ColumnLayout {
    id: root

    readonly property var settings: MeshWorkflow.cfMesh
    readonly property var layers: settings.boundaryLayers

    spacing: 6

    SectionTitle { title: qsTr("Boundary layers") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Layers grow from the boundary faces into the mesh, and their thickness follows the cells at the surface.")
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Layers")
        hint: qsTr("Number of layers. Blank: cfMesh's default, one or none")
        kind: "count"
        value: root.layers.nLayers
        onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.nLayers", number) }
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Thickness ratio")
        hint: qsTr("Ratio between successive layers, above 1. 0 is the default, 1")
        kind: "number"
        value: root.layers.thicknessRatio
        onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.thicknessRatio", number) }
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("First layer's maximum thickness")
        hint: qsTr("In metres. 0 is off")
        kind: "number"
        value: root.layers.maxFirstLayerThickness
        onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.maxFirstLayerThickness", number) }
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Untangle layers")
        hint: qsTr("Smooths and untangles the layer cells until none has a negative volume")
        kind: "bool"
        value: root.layers.untangle
        onEdited: function(checked) { MeshWorkflow.setCfMeshField("boundaryLayers.untangle", checked) }
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Optimise layers")
        hint: qsTr("Smooths the thickness of the layers, which helps when there are many of them")
        kind: "bool"
        value: root.layers.optimise
        onEdited: function(checked) { MeshWorkflow.setCfMeshField("boundaryLayers.optimise", checked) }
    }

    AdvancedSection {
        visible: root.layers.optimise
        CfMeshField {
            Layout.fillWidth: true
            label: qsTr("Recalculate normals")
            hint: qsTr("Calculates the surface normals and aligns the layers' edges with them")
            kind: "bool"
            value: root.layers.reCalculateNormals
            onEdited: function(checked) { MeshWorkflow.setCfMeshField("boundaryLayers.reCalculateNormals", checked) }
        }
        CfMeshField {
            Layout.fillWidth: true
            label: qsTr("Normal smoothing iterations")
            hint: qsTr("0 is cfMesh's default, 5")
            kind: "integer"
            value: root.layers.nSmoothNormals
            onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.nSmoothNormals", number) }
        }
        CfMeshField {
            Layout.fillWidth: true
            label: qsTr("Smoothing iterations")
            hint: qsTr("0 is cfMesh's default, 5")
            kind: "integer"
            value: root.layers.maxNumIterations
            onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.maxNumIterations", number) }
        }
        CfMeshField {
            Layout.fillWidth: true
            label: qsTr("Feature size factor")
            hint: qsTr("Limits the layer thickness where curvature dominates, between 0 and 1. 0 is cfMesh's default, 0.3")
            kind: "number"
            value: root.layers.featureSizeFactor
            onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.featureSizeFactor", number) }
        }
        CfMeshField {
            Layout.fillWidth: true
            label: qsTr("Thickness tolerance")
            hint: qsTr("Limits the difference of thickness between neighbouring points. Lower gives more uniform layers. 0 is off")
            kind: "number"
            value: root.layers.relThicknessTol
            onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.relThicknessTol", number) }
        }
    }

    SectionTitle { title: qsTr("Patches") }
    CfMeshEntryList {
        Layout.fillWidth: true
        path: "boundaryLayers.patches"
        items: root.layers.patches
        nameKey: "patch"
        nameLabel: qsTr("Patch")
        nameHint: qsTr("A patch name, or a regular expression of patch names")
        addLabel: qsTr("Add patch layers")
        defaults: ({ nLayers: -1, thicknessRatio: 0, maxFirstLayerThickness: 0, allowDiscontinuity: false })
        fields: [
            { key: "nLayers", label: qsTr("Layers"), kind: "count", hint: qsTr("Blank: the global count") },
            { key: "thicknessRatio", label: qsTr("Thickness ratio"), kind: "number", hint: qsTr("0 is the global ratio") },
            { key: "maxFirstLayerThickness", label: qsTr("First layer's maximum thickness"), kind: "number", hint: qsTr("0 is the global value") },
            { key: "allowDiscontinuity", label: qsTr("Keep layers to this patch"), kind: "bool", hint: qsTr("The number of layers does not spread to the patches sharing them") }
        ]
    }
}
