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
    readonly property string everyWallChoice: qsTr("Every wall")
    readonly property string patchesOnlyChoice: qsTr("Chosen patches only")

    spacing: 6

    SectionTitle { title: qsTr("Boundary layers") }
    SnappyOption {
        text: root.layers.enabled ? qsTr("Add boundary layers: on") : qsTr("Add boundary layers: off")
        hint: qsTr("Writes cfMesh's boundaryLayers into the meshDict")
        checked: root.layers.enabled
        onToggled: MeshWorkflow.setCfMeshField("boundaryLayers.enabled", checked)
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: root.layers.enabled
              ? qsTr("Layers grow from the boundary faces into the mesh, and their thickness follows the cells at the surface.")
              : qsTr("Off: the mesh has no boundary layers. Turn it on to grow thin cells along the walls, for a turbulence model that resolves the boundary layer, or wall forces. Its settings are kept while it is off.")
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.layers.enabled
        spacing: 6

        // Exactly one of the two is set: layers on every wall, or on the chosen patches only
        ChoiceSettingRow {
            Layout.fillWidth: true
            label: qsTr("Layers on")
            hint: qsTr("Every wall uses the count below. Chosen patches only puts layers on the patches picked below, and no other wall")
            value: root.layers.patchesOnly ? root.patchesOnlyChoice : root.everyWallChoice
            choices: [root.everyWallChoice, root.patchesOnlyChoice]
            onEdited: function(text) { MeshWorkflow.setCfMeshField("boundaryLayers.patchesOnly", text === root.patchesOnlyChoice) }
        }
        CfMeshField {
            Layout.fillWidth: true
            // With chosen patches only, the count of every wall is 0 in the meshDict
            enabled: !root.layers.patchesOnly
            opacity: enabled ? 1 : 0.5
            label: qsTr("Layers")
            hint: qsTr("Layers on every wall. Not used with chosen patches only")
            kind: "integer"
            value: root.layers.nLayers
            path: "boundaryLayers.nLayers"
            onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.nLayers", number) }
        }
        CfMeshField {
            Layout.fillWidth: true
            label: qsTr("Thickness ratio")
            hint: qsTr("Ratio between the thicknesses of successive layers, above 1")
            kind: "number"
            value: root.layers.thicknessRatio
            path: "boundaryLayers.thicknessRatio"
            onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.thicknessRatio", number) }
        }
        CfMeshField {
            Layout.fillWidth: true
            label: qsTr("First layer's maximum thickness")
            hint: qsTr("In metres. 0 is automatic: half the size at the surface")
            kind: "number"
            value: root.layers.maxFirstLayerThickness
            path: "boundaryLayers.maxFirstLayerThickness"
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
                path: "boundaryLayers.nSmoothNormals"
                onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.nSmoothNormals", number) }
            }
            CfMeshField {
                Layout.fillWidth: true
                label: qsTr("Smoothing iterations")
                hint: qsTr("0 is cfMesh's default, 5")
                kind: "integer"
                value: root.layers.maxNumIterations
                path: "boundaryLayers.maxNumIterations"
                onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.maxNumIterations", number) }
            }
            CfMeshField {
                Layout.fillWidth: true
                label: qsTr("Feature size factor")
                hint: qsTr("Limits the layer thickness where curvature dominates, between 0 and 1. 0 is cfMesh's default, 0.3")
                kind: "number"
                value: root.layers.featureSizeFactor
                path: "boundaryLayers.featureSizeFactor"
                onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.featureSizeFactor", number) }
            }
            CfMeshField {
                Layout.fillWidth: true
                label: qsTr("Thickness tolerance")
                hint: qsTr("Limits the difference of thickness between neighbouring points. Lower gives more uniform layers. 0 is off")
                kind: "number"
                value: root.layers.relThicknessTol
                path: "boundaryLayers.relThicknessTol"
                onEdited: function(number) { MeshWorkflow.setCfMeshField("boundaryLayers.relThicknessTol", number) }
            }
        }

        SectionTitle { title: qsTr("Patches") }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: root.layers.patchesOnly
                  ? qsTr("Layers grow from the chosen patches only, each with the count shown under it.")
                  : qsTr("Layers are on every wall. Add patch layers switches to chosen patches only, so the wall count above no longer applies.")
        }
        Label {
            Layout.fillWidth: true
            visible: !root.layers.patchesOnly && root.layers.patches.length > 0
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.mutedText
            text: qsTr("The patches below are kept, but not used until chosen patches only is set.")
        }
        CfMeshEntryList {
            Layout.fillWidth: true
            path: "boundaryLayers.patches"
            items: root.layers.patches
            nameKey: "patch"
            nameLabel: qsTr("Patch")
            nameHint: qsTr("The patch the layers grow from, as the mesh names it")
            addLabel: qsTr("Add patch layers")
            addMode: "pick"
            // A new patch starts with the global values, shown explicitly; with the global
            // count at 0 the patch's count starts at cfMesh's five
            defaults: ({
                nLayers: root.layers.nLayers > 0 ? root.layers.nLayers : 5,
                thicknessRatio: root.layers.thicknessRatio,
                maxFirstLayerThickness: root.layers.maxFirstLayerThickness,
                allowDiscontinuity: false
            })
            fields: [
                { key: "nLayers", label: qsTr("Layers"), kind: "integer", hint: qsTr("Layers on this patch. 0 for none") },
                { key: "thicknessRatio", label: qsTr("Thickness ratio"), kind: "number", hint: qsTr("Ratio between successive layers. 0 follows the global ratio") },
                { key: "maxFirstLayerThickness", label: qsTr("First layer's maximum thickness"), kind: "number", hint: qsTr("In metres. 0 follows the global value") },
                { key: "allowDiscontinuity", label: qsTr("Keep layers to this patch"), kind: "bool", hint: qsTr("The number of layers does not spread to the patches sharing them") }
            ]
            // Opening the choice means layers on the chosen patches, so the switch follows it
            onPickOpened: {
                if (!root.layers.patchesOnly)
                    MeshWorkflow.setCfMeshField("boundaryLayers.patchesOnly", true)
            }
        }
    }
}
