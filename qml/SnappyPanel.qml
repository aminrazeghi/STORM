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
    // patches, features, location, box, or run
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
    // Opening a patch's layers gives it layers, starting from the walls' count
    function openOptions(name, kind) {
        const opening = !(openPatch === name && openKind === kind)
        if (opening && kind === "layers" && !patchData(name).layersOn)
            MeshWorkflow.setPatchLayers(name, Math.max(1, settings.layers))
        toggleOptions(name, kind)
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
    // A level's cell as a phrase, for comparing a level with the block's cells
    function sizeText(level) {
        return hasDomain ? qsTr("cells of %1 m (level %2)").arg(sizeAtLevel(level)).arg(level) : ""
    }
    component Note: Label {
        Layout.fillWidth: true
        visible: text !== ""
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
    }

    spacing: 6

    // ── Feature edges ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.section === "features"
        spacing: 6

        SectionTitle { title: qsTr("Feature edges") }
        SnappyOption {
            text: root.settings.extractFeatures ? qsTr("Extract feature edges: on") : qsTr("Extract feature edges: off")
            hint: qsTr("Runs surfaceFeatureExtract before snappyHexMesh, which refines and snaps to the edges it finds. Otherwise snappyHexMesh looks for edges only while snapping.")
            checked: root.settings.extractFeatures
            onToggled: MeshWorkflow.setSnappyOption("extractFeatures", checked)
        }
        Note {
            text: root.settings.extractFeatures
                  ? qsTr("Applies to every STL: its sharp edges, and the edges between its solids or patches, are found first, and the mesh is refined along them and snapped onto them, so corners stay sharp.")
                  : qsTr("Off: snappyHexMesh finds edges only while snapping, so sharp corners may come out rounded.")
        }
        SettingRow {
            Layout.fillWidth: true
            visible: root.settings.extractFeatures
            label: qsTr("Level")
            hint: qsTr("Split this many times along the feature edges")
            integer: true; minimum: 0
            value: root.settings.featureLevel
            path: "mesh/snappyHexMesh"
            pointer: "featureLevel"
            onEdited: function(number) { MeshWorkflow.setSnappyValue("featureLevel", number) }
        }
        Note {
            visible: root.settings.extractFeatures
            text: root.sizeText(root.settings.featureLevel) !== "" ? qsTr("Along the edges: %1.").arg(root.sizeText(root.settings.featureLevel)) : ""
        }
        AdvancedSection {
            visible: root.settings.extractFeatures
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Included angle")
                hint: qsTr("Degrees. An edge is a feature where its faces meet at less than this: 180 selects every edge. Edges between an STL's solids always count")
                value: root.settings.featureAngle
                path: "mesh/snappyHexMesh"
                pointer: "featureAngle"
                onEdited: function(number) { MeshWorkflow.setSnappyValue("featureAngle", number) }
            }
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Min length")
                hint: qsTr("A connected feature shorter than this is dropped. 0 keeps all")
                value: root.settings.featureMinLength
                path: "mesh/snappyHexMesh"
                pointer: "featureMinLength"
                onEdited: function(number) { MeshWorkflow.setSnappyValue("featureMinLength", number) }
            }
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Min edges")
                hint: qsTr("A connected feature with fewer edges than this is dropped. 0 keeps all")
                integer: true; minimum: 0
                value: root.settings.featureMinEdges
                path: "mesh/snappyHexMesh"
                pointer: "featureMinEdges"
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

        Note {
            text: qsTr("snappyHexMesh keeps the cells on this point's side of the surfaces and removes the rest, so the point must not sit on a surface.")
        }
        Note {
            text: qsTr("To move it, drag the sphere's arrows in the view, or click the view and use the arrow keys, Page Up and Page Down, with Shift for small steps. Or type it below.")
            color: Style.mutedText
        }
        SectionTitle {
            title: MeshWorkflow.meshRegions.length > 0
                   ? qsTr("Point of %1").arg((MeshWorkflow.meshRegions.find(function(region) { return region.index === MeshWorkflow.activeRegion }) || {}).name || "")
                   : qsTr("Point (locationInMesh)")
        }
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
                    value: (MeshWorkflow.snappyMarkers.location || root.settings.location)[index]
                    hint: root.axisNames[index]
                    path: root.hasDomain ? "mesh/snappyHexMesh" : ""
                    pointer: (MeshWorkflow.activeRegion >= 0 ? "regions/" + MeshWorkflow.activeRegion + "/" : "") + "location/" + index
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
        Note {
            visible: MeshWorkflow.activeRegion < 0
            text: root.settings.hasLocation ? qsTr("Set by hand.") : qsTr("Automatic: just inside the domain's corner, so outside the geometry. It follows the domain.")
            color: Style.mutedText
        }
        AppButton {
            Layout.fillWidth: true
            visible: root.settings.hasLocation && MeshWorkflow.activeRegion < 0
            text: qsTr("Use Automatic Location")
            onClicked: MeshWorkflow.resetLocationInMesh()
        }

        // ── Regions: a multi-region mesh, one region per point ──
        SectionTitle { Layout.topMargin: 6; title: qsTr("Regions") }
        Note {
            text: MeshWorkflow.meshRegions.length > 0
                  ? qsTr("Each region is the space its point is in, between the surfaces: snappyHexMesh makes each a cellZone (locationsInMesh) and splitMeshRegions a region of its own, joined to each neighbour by a pair of interface patches (fluid_to_heater, heater_to_fluid). A part with no point is removed. Choose a region to move its point.")
                  : qsTr("One region: the cells around the point. For heat transfer between fluids and solids, add regions here, or give an STL or CAD item a region in the Geometry tab.")
            color: Style.mutedText
        }
        Repeater {
            model: MeshWorkflow.meshRegions
            MeshRegionRow { required property var modelData; region: modelData }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            AppButton {
                Layout.fillWidth: true
                text: MeshWorkflow.meshRegions.length > 0 ? qsTr("Add Fluid Region") : qsTr("Add a Fluid Region")
                enabled: root.hasDomain && !MeshWorkflow.busy
                onClicked: MeshWorkflow.addMeshRegion("fluid")
            }
            AppButton {
                Layout.fillWidth: true
                text: MeshWorkflow.meshRegions.length > 0 ? qsTr("Add Solid Region") : qsTr("Add a Solid Region")
                enabled: root.hasDomain && !MeshWorkflow.busy
                onClicked: MeshWorkflow.addMeshRegion("solid")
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
            text: root.settings.hasRegion ? qsTr("Refinement box: on") : qsTr("Refinement box: off")
            checked: root.settings.hasRegion
            onToggled: MeshWorkflow.setSnappyOption("hasRegion", checked)
        }
        Note {
            text: root.settings.hasRegion
                  ? qsTr("Every cell inside the box, drawn in the view, is refined to the level below. Min and max corners per axis, in metres:")
                  : qsTr("Off. Turn it on for smaller cells in a part of the volume away from the surfaces, such as a wake.")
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
                    path: "mesh/snappyHexMesh"
                    pointer: "regionMin/" + regionRow.index
                    onEdited: function(number) { MeshWorkflow.setRefinementBox("min", regionRow.index, number) }
                }
                NumberField {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 10
                    value: root.settings.regionMax[regionRow.index]
                    path: "mesh/snappyHexMesh"
                    pointer: "regionMax/" + regionRow.index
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
            path: "mesh/snappyHexMesh"
            pointer: "regionLevel"
            onEdited: function(number) { MeshWorkflow.setSnappyValue("regionLevel", number) }
        }
        Note {
            visible: root.settings.hasRegion
            text: root.sizeText(root.settings.regionLevel) !== "" ? qsTr("In the box: %1.").arg(root.sizeText(root.settings.regionLevel)) : ""
        }
    }

    // ── Patches: the surfaces, how finely they are refined, and their layers ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.section === "patches"
        spacing: 6

        SectionTitle { title: qsTr("Refinement") }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Surface min")
            hint: qsTr("Cells next to the surface are split this many times at least")
            integer: true; minimum: 0
            value: root.settings.surfaceLevelMin
            path: "mesh/snappyHexMesh"
            pointer: "surfaceLevelMin"
            onEdited: function(number) { MeshWorkflow.setSnappyValue("surfaceLevelMin", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Surface max")
            hint: qsTr("Split up to this many times where the surface curves sharply")
            integer: true; minimum: 0
            value: root.settings.surfaceLevelMax
            path: "mesh/snappyHexMesh"
            pointer: "surfaceLevelMax"
            onEdited: function(number) { MeshWorkflow.setSnappyValue("surfaceLevelMax", number) }
        }
        Note {
            text: root.hasDomain
                  ? qsTr("Cells of %1 m in the block become %2 m at the surface, and down to %3 m where it curves sharply. Each level halves them. These apply to every patch without levels of its own.")
                    .arg(root.sizeAtLevel(0)).arg(root.sizeAtLevel(root.settings.surfaceLevelMin))
                    .arg(root.sizeAtLevel(Math.max(root.settings.surfaceLevelMin, root.settings.surfaceLevelMax)))
                  : ""
        }

        SectionTitle { title: qsTr("Boundary layers") }
        SnappyOption {
            text: root.settings.addLayers ? qsTr("Layers on every wall: on") : qsTr("Layers on every wall: off")
            hint: qsTr("Walls are STL patches of type wall, and STLs without patches")
            checked: root.settings.addLayers
            onToggled: MeshWorkflow.setSnappyOption("addLayers", checked)
        }
        Note {
            text: root.settings.addLayers
                  ? qsTr("Every wall grows %1 layers; other patches none, unless given layers below. snappyHexMesh leaves out layers where they would spoil the mesh, so check the result.").arg(root.settings.layers)
                  : root.settings.usesLayers
                    ? qsTr("Only the patches given layers below grow them.")
                    : qsTr("No layers. Turn this on for every wall, or choose a patch's layers button below for that patch alone.")
        }

        SectionTitle { title: qsTr("Patch by patch") }
        Note {
            text: qsTr("A patch's icons give it its own refinement or layers; a tinted icon is in use. Double-click a name to rename it. Sides of the domain appear once renamed in the Background Mesh section.")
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
                    sizeAt: root.sizeAtLevel
                    open: root.openPatch === modelData ? root.openKind : ""
                    onOpenRequested: function(kind) { root.openOptions(modelData, kind) }
                    onRenameStlRequested: function(id, newId) { root.renameStlRequested(id, newId) }
                }
            }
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
                hint: qsTr("Cells of each size before the next level, so sizes change gradually")
                integer: true
                value: root.settings.cellsBetweenLevels
                path: "mesh/snappyHexMesh"
                pointer: "cellsBetweenLevels"
                onEdited: function(number) { MeshWorkflow.setSnappyValue("cellsBetweenLevels", number) }
            }
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Layers on a wall")
                hint: qsTr("The count every wall grows, and where a patch's layers start")
                integer: true
                value: root.settings.layers
                path: "mesh/snappyHexMesh"
                pointer: "layers"
                onEdited: function(number) { MeshWorkflow.setSnappyValue("layers", number) }
            }
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Expansion ratio")
                hint: qsTr("Each layer's thickness over the one below it")
                value: root.settings.expansionRatio
                path: "mesh/snappyHexMesh"
                pointer: "expansionRatio"
                onEdited: function(number) { MeshWorkflow.setSnappyValue("expansionRatio", number) }
            }
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Final thickness")
                hint: qsTr("Of the layer furthest from the wall, relative to the cell beside it")
                value: root.settings.finalLayerThickness
                path: "mesh/snappyHexMesh"
                pointer: "finalLayerThickness"
                onEdited: function(number) { MeshWorkflow.setSnappyValue("finalLayerThickness", number) }
            }
            SettingRow {
                Layout.fillWidth: true
                label: qsTr("Min thickness")
                hint: qsTr("Layers are not added where they would be thinner than this")
                value: root.settings.minThickness
                path: "mesh/snappyHexMesh"
                pointer: "minThickness"
                onEdited: function(number) { MeshWorkflow.setSnappyValue("minThickness", number) }
            }
        }
    }

    // ── Run ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.section === "run"
        spacing: 6

        Note {
            text: qsTr("Useful for difficult geometry: run Block Mesh, Castellate, Snap, and Add Layers one at a time, look at each step's mesh in the view, and repeat a step with new settings. Merge Steps then makes the last one the case's mesh.")
        }
        SnappyOption {
            text: root.settings.separateSteps ? qsTr("Step by step: on") : qsTr("Step by step: off")
            hint: qsTr("Each step's mesh is kept, so it can be displayed, and a step repeated with new settings")
            checked: root.settings.separateSteps
            onToggled: MeshWorkflow.setSnappyOption("separateSteps", checked)
        }
        Note {
            visible: !root.settings.separateSteps
            color: Style.mutedText
            text: qsTr("Off: Generate Mesh runs every step in one go, which is what most meshes need.")
        }
        SectionTitle { title: qsTr("Steps"); visible: root.settings.separateSteps }
        Repeater {
            model: root.settings.separateSteps ? MeshWorkflow.snappySteps : []
            AppButton {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                text: (modelData.done ? "✓ " : (index + 1) + ". ") + modelData.label
                enabled: modelData.available && MeshWorkflow.snappyBlockedReason === "" && !MeshWorkflow.busy
                onClicked: MeshWorkflow.runSnappyStep(modelData.id)
            }
        }
        AppButton {
            Layout.fillWidth: true
            visible: root.settings.separateSteps
            primary: true
            text: qsTr("Merge Steps into One Mesh")
            enabled: MeshWorkflow.canMergeSteps && !MeshWorkflow.busy
            ToolTip.text: qsTr("Keeps the last step's mesh as the case's mesh, and deletes the copies of the steps")
            ToolTip.visible: hovered
            ToolTip.delay: 500
            onClicked: MeshWorkflow.mergeSnappySteps()
        }
        SectionTitle { title: qsTr("Processes"); Layout.topMargin: 6 }
        // Processes are the project's, chosen when it was created
        Note {
            text: root.settings.processors > 1
                  ? qsTr("snappyHexMesh runs on %1 processes with MPI, as set when the project was created.").arg(root.settings.processors)
                  : qsTr("snappyHexMesh runs serially, as set when the project was created.")
        }
        SnappyOption {
            visible: root.settings.processors > 1 && !root.settings.separateSteps
            text: qsTr("Reconstruct mesh when done")
            hint: qsTr("Otherwise the mesh stays in the processor directories")
            checked: root.settings.reconstruct
            onToggled: MeshWorkflow.setSnappyOption("reconstruct", checked)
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
