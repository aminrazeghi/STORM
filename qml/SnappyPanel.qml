import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// snappyHexMesh around the project's STLs. The HexMesh tab's block is its background mesh.
ColumnLayout {
    id: root

    required property var domain
    property bool arrowsShown: true
    signal arrowsToggled(bool shown)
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

    Label {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Background mesh: the block in the HexMesh tab.")
    }
    Label { text: qsTr("Surfaces"); font.pixelSize: 12; font.bold: true; color: Style.textColor; Layout.leftMargin: 8 }
    Repeater {
        model: MeshWorkflow.snappySurfaces
        Label {
            required property var modelData
            readonly property var report: modelData.report
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: report && report.complete && !report.closed ? "#e06c75" : Style.textColor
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

    Label { text: qsTr("Refinement"); font.pixelSize: 12; font.bold: true; color: Style.textColor; Layout.leftMargin: 8; Layout.topMargin: 6 }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        spacing: 4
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
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Cells between levels")
            integer: true
            value: root.settings.cellsBetweenLevels
            onEdited: function(number) { MeshWorkflow.setSnappyValue("cellsBetweenLevels", number) }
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
    }

    SnappyOption {
        Layout.topMargin: 6
        text: qsTr("Extract feature edges")
        hint: qsTr("Runs surfaceFeatureExtract before snappyHexMesh, which refines and snaps to the edges it finds. Otherwise snappyHexMesh looks for edges only while snapping.")
        checked: root.settings.extractFeatures
        onToggled: MeshWorkflow.setSnappyOption("extractFeatures", checked)
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        visible: root.settings.extractFeatures
        spacing: 4
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Included angle")
            hint: qsTr("Degrees. An edge is a feature where its faces meet at less than this: 180 selects every edge. Edges between an STL's solids always count")
            value: root.settings.featureAngle
            onEdited: function(number) { MeshWorkflow.setSnappyValue("featureAngle", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Level")
            hint: qsTr("Split this many times along the feature edges")
            integer: true; minimum: 0
            value: root.settings.featureLevel
            onEdited: function(number) { MeshWorkflow.setSnappyValue("featureLevel", number) }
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
    }
    SnappyOption {
        visible: root.settings.extractFeatures
        text: qsTr("Keep open edges")
        hint: qsTr("Edges with one face, along a hole or the rim of an open surface")
        checked: root.settings.featureOpenEdges
        onToggled: MeshWorkflow.setSnappyOption("featureOpenEdges", checked)
    }
    SnappyOption {
        visible: root.settings.extractFeatures
        text: qsTr("Keep non-manifold edges")
        hint: qsTr("Edges with more than two faces, where surfaces join")
        checked: root.settings.featureNonManifoldEdges
        onToggled: MeshWorkflow.setSnappyOption("featureNonManifoldEdges", checked)
    }

    Label { text: qsTr("Location in mesh"); font.pixelSize: 12; font.bold: true; color: Style.textColor; Layout.leftMargin: 8; Layout.topMargin: 6 }
    Label {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("The mesh is kept on this point's side of the surfaces: outside the STL for a flow around it. The sphere shows it: drag its arrows, or click the view and use the arrow keys, Page Up and Page Down, with Shift for small steps.")
    }
    CheckBox {
        id: arrowsBox
        Layout.fillWidth: true
        Layout.leftMargin: 4
        implicitHeight: 26
        font.pixelSize: 11
        text: qsTr("Show move arrows")
        checked: root.arrowsShown
        ToolTip.text: qsTr("Hidden, the arrows and keys do not move it. Turns off when a mesh finishes.")
        ToolTip.visible: hovered
        ToolTip.delay: 500
        onToggled: root.arrowsToggled(checked)
        contentItem: Text {
            text: arrowsBox.text
            font: arrowsBox.font
            color: Style.textColor
            leftPadding: arrowsBox.indicator.width + 4
            verticalAlignment: Text.AlignVCenter
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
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
    Button {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        implicitHeight: 28
        font.pixelSize: 11
        visible: root.settings.hasLocation
        text: qsTr("Use Automatic Location")
        onClicked: MeshWorkflow.resetLocationInMesh()
    }
    Label {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        visible: text !== ""
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: "#e5c07b"
        text: MeshWorkflow.locationWarning
    }

    CheckBox {
        id: regionBox
        Layout.fillWidth: true
        Layout.leftMargin: 4
        Layout.topMargin: 6
        implicitHeight: 26
        font.pixelSize: 11
        text: qsTr("Refinement box")
        checked: root.settings.hasRegion
        onToggled: MeshWorkflow.setSnappyOption("hasRegion", checked)
        contentItem: Text {
            text: regionBox.text
            font: regionBox.font
            color: Style.textColor
            leftPadding: regionBox.indicator.width + 4
            verticalAlignment: Text.AlignVCenter
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        visible: root.settings.hasRegion
        spacing: 4
        Repeater {
            model: 3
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
            label: qsTr("Level")
            integer: true
            value: root.settings.regionLevel
            onEdited: function(number) { MeshWorkflow.setSnappyValue("regionLevel", number) }
        }
    }

    CheckBox {
        id: layersBox
        Layout.fillWidth: true
        Layout.leftMargin: 4
        implicitHeight: 26
        font.pixelSize: 11
        text: qsTr("Add layers")
        checked: root.settings.addLayers
        onToggled: MeshWorkflow.setSnappyOption("addLayers", checked)
        contentItem: Text {
            text: layersBox.text
            font: layersBox.font
            color: Style.textColor
            leftPadding: layersBox.indicator.width + 4
            verticalAlignment: Text.AlignVCenter
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        visible: root.settings.addLayers
        spacing: 4
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Layers")
            integer: true
            value: root.settings.layers
            onEdited: function(number) { MeshWorkflow.setSnappyValue("layers", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Expansion ratio")
            value: root.settings.expansionRatio
            onEdited: function(number) { MeshWorkflow.setSnappyValue("expansionRatio", number) }
        }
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

    Label { text: qsTr("Patches"); font.pixelSize: 12; font.bold: true; color: Style.textColor; Layout.leftMargin: 8; Layout.topMargin: 6 }
    Label {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Double-click a name to rename it. Sides of the domain appear once renamed in the HexMesh tab.")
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

    Label { text: qsTr("Run"); font.pixelSize: 12; font.bold: true; color: Style.textColor; Layout.leftMargin: 8; Layout.topMargin: 6 }
    SettingRow {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        label: qsTr("Processes")
        hint: qsTr("Above 1, runs with MPI: decomposePar, then snappyHexMesh on this many processes")
        integer: true; minimum: 1
        value: root.settings.processors
        onEdited: function(number) { MeshWorkflow.setSnappyValue("processors", number) }
    }
    CheckBox {
        id: reconstructBox
        Layout.fillWidth: true
        Layout.leftMargin: 4
        implicitHeight: 26
        font.pixelSize: 11
        visible: root.settings.processors > 1 && !root.settings.separateSteps
        text: qsTr("Reconstruct mesh when done")
        checked: root.settings.reconstruct
        ToolTip.text: qsTr("Otherwise the mesh stays in the processor directories")
        ToolTip.visible: hovered
        ToolTip.delay: 500
        onToggled: MeshWorkflow.setSnappyOption("reconstruct", checked)
        contentItem: Text {
            text: reconstructBox.text
            font: reconstructBox.font
            color: Style.textColor
            leftPadding: reconstructBox.indicator.width + 4
            verticalAlignment: Text.AlignVCenter
        }
    }
    CheckBox {
        id: separateBox
        Layout.fillWidth: true
        Layout.leftMargin: 4
        implicitHeight: 26
        font.pixelSize: 11
        text: qsTr("Run each step separately")
        checked: root.settings.separateSteps
        ToolTip.text: qsTr("Each step's mesh is kept, so it can be displayed, and a step repeated with new settings")
        ToolTip.visible: hovered
        ToolTip.delay: 500
        onToggled: MeshWorkflow.setSnappyOption("separateSteps", checked)
        contentItem: Text {
            text: separateBox.text
            font: separateBox.font
            color: Style.textColor
            leftPadding: separateBox.indicator.width + 4
            verticalAlignment: Text.AlignVCenter
        }
    }

    Button {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        Layout.topMargin: 6
        implicitHeight: 30
        font.pixelSize: 11
        visible: !root.settings.separateSteps
        text: qsTr("Generate")
        enabled: MeshWorkflow.snappyBlockedReason === "" && !MeshWorkflow.busy
        onClicked: MeshWorkflow.generateSnappyMesh()
    }
    Repeater {
        model: root.settings.separateSteps ? MeshWorkflow.snappySteps : []
        Button {
            required property var modelData
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            implicitHeight: 30
            font.pixelSize: 11
            text: (modelData.done ? "✓ " : "") + modelData.label
            enabled: modelData.available && MeshWorkflow.snappyBlockedReason === "" && !MeshWorkflow.busy
            onClicked: MeshWorkflow.runSnappyStep(modelData.id)
        }
    }
    Button {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        implicitHeight: 30
        font.pixelSize: 11
        visible: root.settings.separateSteps
        text: qsTr("Merge Steps into One Mesh")
        enabled: MeshWorkflow.canMergeSteps && !MeshWorkflow.busy
        ToolTip.text: qsTr("Keeps the last step's mesh as the case's mesh, and deletes the copies of the steps")
        ToolTip.visible: hovered
        ToolTip.delay: 500
        onClicked: MeshWorkflow.mergeSnappySteps()
    }
    Label {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        visible: MeshWorkflow.meshDecomposed
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("The mesh is only in the processor directories.")
    }
    Button {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        implicitHeight: 30
        font.pixelSize: 11
        visible: MeshWorkflow.meshDecomposed
        enabled: !MeshWorkflow.busy
        text: qsTr("Reconstruct Mesh")
        onClicked: MeshWorkflow.reconstructMesh()
    }
}
