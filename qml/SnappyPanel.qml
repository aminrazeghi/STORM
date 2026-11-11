import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// snappyHexMesh around the project's STLs, one section at a time. The Background Mesh
// section's block is its background mesh.
ColumnLayout {
    id: root

    required property var domain
    // surface, features, location, box, layers, patches, or run
    required property string section
    property bool arrowsShown: true
    signal arrowsToggled(bool shown)
    property bool sphereShown: true
    signal sphereToggled(bool shown)
    signal renameStlRequested(string id, string newId)

    // The rows stay when only a patch's values change, so a field keeps its focus and
    // a row its options
    property var patchNames: []
    function updatePatchNames() {
        const names = MeshWorkflow.snappyPatches.map(function(patch) { return patch.name })
        if (JSON.stringify(names) !== JSON.stringify(patchNames))
            patchNames = names
    }
    function patchData(name) {
        const found = MeshWorkflow.snappyPatches.find(function(patch) { return patch.name === name })
        return found || { name: name, kind: "side", stl: "", refinable: false, refine: false, levelMin: 0, levelMax: 0, layersOn: false, layersOwn: false, layers: 0 }
    }
    Component.onCompleted: updatePatchNames()
    Connections {
        target: MeshWorkflow
        function onSnappyPatchesChanged() { root.updatePatchNames() }
    }

    // One row's options at a time
    property string openPatch: ""
    property string openKind: ""
    function toggleOptions(name, kind) {
        const closing = openPatch === name && openKind === kind
        openPatch = closing ? "" : name
        openKind = closing ? "" : kind
    }
    readonly property var settings: MeshWorkflow.snappy
    readonly property bool hasDomain: domain.min !== undefined
    readonly property var axisNames: ["x", "y", "z"]

    function sizeAtLevel(level) {
        if (!hasDomain)
            return ""
        var largest = 0
        for (var axis = 0; axis < 3; ++axis)
            largest = Math.max(largest, (domain.max[axis] - domain.min[axis]) / domain.cells[axis])
        return Number((largest / Math.pow(2, level)).toPrecision(3))
    }

    spacing: 6

    // ── Surface ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.section === "surface"
        spacing: 6

        SectionTitle { title: qsTr("Refinement") }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Surface min")
            hint: qsTr("Cells next to the surface are split this many times at least")
            integer: true; minimum: 0
            value: root.settings.surfaceLevelMin
            onEdited: function(number) { MeshWorkflow.setSnappyValue("surfaceLevelMin", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Surface max")
            hint: qsTr("Split up to this many times where the surface curves sharply")
            integer: true; minimum: 0
            value: root.settings.surfaceLevelMax
            onEdited: function(number) { MeshWorkflow.setSnappyValue("surfaceLevelMax", number) }
        }
        Label {
            Layout.fillWidth: true
            visible: root.hasDomain
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: qsTr("Cell size: %1 in the block, %2 at the surface")
                  .arg(root.sizeAtLevel(0)).arg(root.sizeAtLevel(root.settings.surfaceLevelMin))
        }
        SectionTitle { title: qsTr("Surfaces") }
        Repeater {
            model: MeshWorkflow.snappySurfaces
            Label {
                required property var modelData
                readonly property var report: modelData.report
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: report && report.complete && !report.closed ? Style.errorColor : Style.textColor
                text: {
                    var line = qsTr("%1: patch %2").arg(modelData.file).arg(modelData.patch)
                    if (report && report.complete) {
                        line += report.closed ? qsTr(", closed, %1 triangles").arg(report.triangles)
                                              : qsTr(", NOT closed (%1 open edges)").arg(report.openEdges)
                        line += qsTr("\nBounds: %1").arg(report.boundingBox)
                    }
                    return line
                }
            }
        }
        AdvancedSection {
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Cells between levels")
                integer: true
                value: root.settings.cellsBetweenLevels
                onEdited: function(number) { MeshWorkflow.setSnappyValue("cellsBetweenLevels", number) }
            }
        }
    }

    // ── Feature edges ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.section === "features"
        spacing: 6

        SectionTitle { title: qsTr("Feature edges") }
        SnappyOption {
            text: qsTr("Extract feature edges")
            hint: qsTr("Runs surfaceFeatureExtract before snappyHexMesh, which refines and snaps to the edges it finds. Otherwise snappyHexMesh looks for edges only while snapping.")
            checked: root.settings.extractFeatures
            onToggled: MeshWorkflow.setSnappyOption("extractFeatures", checked)
        }
        SettingRow {
            Layout.fillWidth: true
            visible: root.settings.extractFeatures
            label: qsTr("Level")
            hint: qsTr("Split this many times along the feature edges")
            integer: true; minimum: 0
            value: root.settings.featureLevel
            onEdited: function(number) { MeshWorkflow.setSnappyValue("featureLevel", number) }
        }
        AdvancedSection {
            visible: root.settings.extractFeatures
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Included angle")
                hint: qsTr("Degrees. An edge is a feature where its faces meet at less than this: 180 selects every edge. Edges between an STL's solids always count")
                value: root.settings.featureAngle
                onEdited: function(number) { MeshWorkflow.setSnappyValue("featureAngle", number) }
            }
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Min length")
                hint: qsTr("A connected feature shorter than this is dropped. 0 keeps all")
                value: root.settings.featureMinLength
                onEdited: function(number) { MeshWorkflow.setSnappyValue("featureMinLength", number) }
            }
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Min edges")
                hint: qsTr("A connected feature with fewer edges than this is dropped. 0 keeps all")
                integer: true; minimum: 0
                value: root.settings.featureMinEdges
                onEdited: function(number) { MeshWorkflow.setSnappyValue("featureMinEdges", number) }
            }
            SnappyOption {
                text: qsTr("Keep open edges")
                hint: qsTr("Edges with one face, along a hole or the rim of an open surface")
                checked: root.settings.featureOpenEdges
                onToggled: MeshWorkflow.setSnappyOption("featureOpenEdges", checked)
            }
            SnappyOption {
                text: qsTr("Keep non-manifold edges")
                hint: qsTr("Edges with more than two faces, where surfaces join")
                checked: root.settings.featureNonManifoldEdges
                onToggled: MeshWorkflow.setSnappyOption("featureNonManifoldEdges", checked)
            }
        }
    }

    // ── Location in mesh ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.section === "location"
        spacing: 6

        SectionTitle { title: qsTr("Location in mesh") }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: 3
                NumberField {
                    required property int index
                    Layout.fillWidth: true
                    Layout.preferredWidth: 10
                    enabled: root.hasDomain
                    value: root.settings.location[index]
                    ToolTip.text: root.axisNames[index]
                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    onEdited: function(number) { MeshWorkflow.setLocationInMesh(index, number) }
                }
            }
        }
        SnappyOption {
            text: qsTr("Show move arrows")
            hint: qsTr("Hidden, the arrows and keys do not move it. Turns off when a mesh finishes.")
            checked: root.arrowsShown
            onToggled: root.arrowsToggled(checked)
        }
        SnappyOption {
            text: qsTr("Show location sphere")
            hint: qsTr("Display only: the point stays where it is.")
            checked: root.sphereShown
            onToggled: root.sphereToggled(checked)
        }
        Label {
            Layout.fillWidth: true
            visible: text !== ""
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.warningColor
            text: MeshWorkflow.locationWarning
        }
        AdvancedSection {
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: Style.textColor
                text: qsTr("The mesh is kept on this point's side of the surfaces: outside the STL for a flow around it. Drag the sphere's arrows, or click the view and use the arrow keys, Page Up and Page Down, with Shift for small steps.")
            }
            AppButton {
                Layout.fillWidth: true
                visible: root.settings.hasLocation
                text: qsTr("Use Automatic Location")
                onClicked: MeshWorkflow.resetLocationInMesh()
            }
        }
    }

    // ── Refinement box ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.section === "box"
        spacing: 6

        SectionTitle { title: qsTr("Refinement box") }
        SnappyOption {
            text: qsTr("Refinement box")
            checked: root.settings.hasRegion
            onToggled: MeshWorkflow.setSnappyOption("hasRegion", checked)
        }
        Repeater {
            model: root.settings.hasRegion ? 3 : 0
            RowLayout {
                id: regionRow
                required property int index
                Layout.fillWidth: true
                spacing: 4
                Label { text: root.axisNames[regionRow.index]; font.pixelSize: 11; color: Style.textColor; Layout.preferredWidth: 12 }
                NumberField {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 10
                    value: root.settings.regionMin[regionRow.index]
                    onEdited: function(number) { MeshWorkflow.setRefinementBox("min", regionRow.index, number) }
                }
                NumberField {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 10
                    value: root.settings.regionMax[regionRow.index]
                    onEdited: function(number) { MeshWorkflow.setRefinementBox("max", regionRow.index, number) }
                }
            }
        }
        SettingRow {
            Layout.fillWidth: true
            visible: root.settings.hasRegion
            label: qsTr("Level")
            integer: true
            value: root.settings.regionLevel
            onEdited: function(number) { MeshWorkflow.setSnappyValue("regionLevel", number) }
        }
    }

    // ── Layers ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.section === "layers"
        spacing: 6

        SectionTitle { title: qsTr("Boundary layers") }
        SnappyOption {
            text: qsTr("Add layers")
            checked: root.settings.addLayers
            onToggled: MeshWorkflow.setSnappyOption("addLayers", checked)
        }
        SettingRow {
            Layout.fillWidth: true
            visible: root.settings.addLayers
            label: qsTr("Layers")
            integer: true
            value: root.settings.layers
            onEdited: function(number) { MeshWorkflow.setSnappyValue("layers", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            visible: root.settings.addLayers
            label: qsTr("Expansion ratio")
            value: root.settings.expansionRatio
            onEdited: function(number) { MeshWorkflow.setSnappyValue("expansionRatio", number) }
        }
        AdvancedSection {
            visible: root.settings.addLayers
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Final thickness")
                hint: qsTr("Of the layer furthest from the wall, relative to the cell beside it")
                value: root.settings.finalLayerThickness
                onEdited: function(number) { MeshWorkflow.setSnappyValue("finalLayerThickness", number) }
            }
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Min thickness")
                hint: qsTr("Layers are not added where they would be thinner than this")
                value: root.settings.minThickness
                onEdited: function(number) { MeshWorkflow.setSnappyValue("minThickness", number) }
            }
        }
    }

    // ── Per patch ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.section === "patches"
        spacing: 6

        SectionTitle { title: qsTr("Patches") }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: qsTr("Double-click a name to rename it. Sides of the domain appear once renamed in the Background Mesh section.")
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }
            Repeater {
                model: root.patchNames
                SnappyPatchRow {
                    required property string modelData
                    Layout.fillWidth: true
                    patch: root.patchData(modelData)
                    layersAvailable: root.settings.addLayers
                    open: root.openPatch === modelData ? root.openKind : ""
                    onOpenRequested: function(kind) { root.toggleOptions(modelData, kind) }
                    onRenameStlRequested: function(id, newId) { root.renameStlRequested(id, newId) }
                }
            }
        }
    }

    // ── Run ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.section === "run"
        spacing: 6

        SectionTitle { title: qsTr("Steps") }
        // Processes are the project's, chosen when it was created
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: root.settings.processors > 1
                  ? qsTr("snappyHexMesh runs on %1 processes with MPI, as set when the project was created.").arg(root.settings.processors)
                  : qsTr("snappyHexMesh runs serially, as set when the project was created.")
        }
        Repeater {
            model: root.settings.separateSteps ? MeshWorkflow.snappySteps : []
            AppButton {
                required property var modelData
                Layout.fillWidth: true
                primary: true
                text: (modelData.done ? "✓ " : "") + modelData.label
                enabled: modelData.available && MeshWorkflow.snappyBlockedReason === "" && !MeshWorkflow.busy
                onClicked: MeshWorkflow.runSnappyStep(modelData.id)
            }
        }
        AppButton {
            Layout.fillWidth: true
            visible: root.settings.separateSteps
            text: qsTr("Merge Steps into One Mesh")
            enabled: MeshWorkflow.canMergeSteps && !MeshWorkflow.busy
            ToolTip.text: qsTr("Keeps the last step's mesh as the case's mesh, and deletes the copies of the steps")
            ToolTip.visible: hovered
            ToolTip.delay: 500
            onClicked: MeshWorkflow.mergeSnappySteps()
        }
        AdvancedSection {
            SnappyOption {
                visible: root.settings.processors > 1 && !root.settings.separateSteps
                text: qsTr("Reconstruct mesh when done")
                hint: qsTr("Otherwise the mesh stays in the processor directories")
                checked: root.settings.reconstruct
                onToggled: MeshWorkflow.setSnappyOption("reconstruct", checked)
            }
            SnappyOption {
                text: qsTr("Run each step separately")
                hint: qsTr("Each step's mesh is kept, so it can be displayed, and a step repeated with new settings")
                checked: root.settings.separateSteps
                onToggled: MeshWorkflow.setSnappyOption("separateSteps", checked)
            }
        }
    }

    Label {
        Layout.fillWidth: true
        visible: MeshWorkflow.meshDecomposed
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("The mesh is only in the processor directories.")
    }
    AppButton {
        Layout.fillWidth: true
        visible: MeshWorkflow.meshDecomposed
        enabled: !MeshWorkflow.busy
        text: qsTr("Reconstruct Mesh")
        onClicked: MeshWorkflow.reconstructMesh()
    }
}
