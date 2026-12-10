import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import FluidDomain
import MeshWorkflow
import "."

// The Geometry tab: what is selected in the view and the STL, patch, or CAD item chosen in
// the tree, or a section acting on one STL (splitting it by angle, or a repair), or on a CAD
// part (extracting its fluid domain)
ColumnLayout {
    id: root

    required property var chosen
    required property var actorModel
    property var viewport: null
    property var bounds: ({})
    // The CAD part the Fluid Domain section acts on
    function chooseCadPart(id) { fluidPanel.choose(id) }
    // "surfaces", "fluid-domain", "split", "check", "clean", or "subset"
    property string tool: "surfaces"
    signal createPatchRequested()
    signal stlEditRequested(string kind, string id)

    readonly property int selectedCount: viewport ? viewport.selectedParts.length : 0
    readonly property bool showsSplit: tool === "split"
    readonly property bool showsRepair: ["check", "clean", "subset"].indexOf(tool) >= 0
    readonly property bool showsFluid: tool === "fluid-domain"
    readonly property bool showsPlane: tool === "split-plane"
    // Sections that act on one STL, chosen at their top
    readonly property bool showsTarget: showsSplit || showsRepair
    // Sections of their own, in place of what is chosen in the tree
    readonly property bool showsOwn: showsTarget || showsFluid || showsPlane
    readonly property bool showsStl: !showsOwn && chosen.kind === "stl"
    readonly property bool showsPatch: !showsOwn && chosen.kind === "patch"
    readonly property var cadItem: !showsOwn && chosen.kind === "cad"
                                   ? ProjectManager.cadItems.find(function(item) { return item.id === root.chosen.id }) : undefined
    readonly property var stlBounds: showsStl ? bounds[chosen.id] : undefined
    readonly property var patch: showsPatch ? MeshWorkflow.stlPatches.find(function(entry) {
        return entry.stl === root.chosen.stl && entry.name === root.chosen.name
    }) : undefined
    readonly property var patchTypes: ["wall", "inlet", "outlet", "symmetry", "patch"]

    // What Split by Angle and the repairs act on: the STL chosen in the tree or
    // clicked in the view
    property string splitStl: ""
    property double splitAngle: 30
    readonly property var stlIds: {
        var ids = []
        for (var i = 0; i < actorModel.count; i++)
            ids.push(actorModel.get(i).actorId)
        return ids
    }
    function followStl(id) {
        if (id && stlIds.indexOf(id) >= 0)
            splitStl = id
    }
    onChosenChanged: {
        followStl(chosen.kind === "patch" || chosen.kind === "part" ? chosen.stl : chosen.id)
        if (chosen.kind === "cad")
            fluidPanel.choose(chosen.id)
        if (showsPlane && (chosen.kind === "cad" || chosen.kind === "stl"))
            planePanel.choose(chosen.id, chosen.kind)
    }
    // An STL reloaded after an edit leaves the list for a moment: it stays chosen when it
    // comes back, rather than the first in the list
    property string reloadingStl: ""
    onStlIdsChanged: {
        if (reloadingStl !== "" && stlIds.indexOf(reloadingStl) >= 0) {
            splitStl = reloadingStl
            reloadingStl = ""
        } else if (stlIds.indexOf(splitStl) < 0) {
            if (splitStl !== "")
                reloadingStl = splitStl
            splitStl = stlIds.length > 0 ? stlIds[0] : ""
        }
    }
    Connections {
        target: root.viewport
        function onPartSelectionChanged() { root.followStl(root.viewport.selectedStl) }
    }

    spacing: 0

    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 0

            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: 10
                spacing: 6

                // ── Selection ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: !root.showsOwn
                    spacing: 6
                    SectionTitle { title: qsTr("Selection in the view") }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: root.actorModel.count === 0 && ProjectManager.cadItems.length > 0
                              ? qsTr("The project's CAD becomes STL in the Meshing tab. Choose a part in the tree, or open Fluid Domain to mesh the cavity inside one.")
                              : root.actorModel.count === 0
                              ? qsTr("No geometry yet. Import an STL or STEP file to begin.")
                              : root.selectedCount > 0
                                ? qsTr("%n surface(s) of %1 selected. Click the background to clear.", "", root.selectedCount).arg(root.viewport.selectedStl)
                                : qsTr("Click a surface in the view. Ctrl+click adds more.")
                    }
                }

                // ── An STL ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.showsStl
                    spacing: 6
                    SectionTitle { title: qsTr("STL"); Layout.topMargin: 10 }
                    Label { Layout.fillWidth: true; text: root.chosen.id || ""; color: Style.white; font.pixelSize: 12; font.bold: true; elide: Text.ElideRight }
                    Label {
                        Layout.fillWidth: true
                        visible: root.stlBounds !== undefined
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: visible ? qsTr("Size: %1 × %2 × %3 m")
                                        .arg(Number((root.stlBounds[1] - root.stlBounds[0]).toPrecision(4)))
                                        .arg(Number((root.stlBounds[3] - root.stlBounds[2]).toPrecision(4)))
                                        .arg(Number((root.stlBounds[5] - root.stlBounds[4]).toPrecision(4))) : ""
                    }
                    SuppressCheckBox { geometryId: root.showsStl ? root.chosen.id : "" }
                    GeometryRegionChoice { geometryId: root.showsStl ? root.chosen.id : "" }
                    AdvancedSection {
                        Repeater {
                            model: [
                                { kind: "scale", label: qsTr("Scale…") },
                                { kind: "translate", label: qsTr("Translate…") },
                                { kind: "rotate", label: qsTr("Rotate…") },
                                { kind: "split", label: qsTr("Split by Angle…") },
                                { kind: "check", label: qsTr("Check…") },
                                { kind: "clean", label: qsTr("Clean…") },
                                { kind: "subset", label: qsTr("Subset…") }
                            ]
                            AppButton {
                                required property var modelData
                                Layout.fillWidth: true
                                text: modelData.label
                                enabled: !MeshWorkflow.busy
                                onClicked: root.stlEditRequested(modelData.kind, root.chosen.id)
                            }
                        }
                    }
                }

                // ── A CAD item ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.cadItem !== undefined
                    spacing: 6
                    SectionTitle { title: root.cadItem && root.cadItem.kind === "fluid" ? qsTr("Fluid domain") : qsTr("CAD part"); Layout.topMargin: 10 }
                    Label { Layout.fillWidth: true; text: root.chosen.id || ""; color: Style.white; font.pixelSize: 12; font.bold: true; elide: Text.ElideRight }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: !root.cadItem ? ""
                              : root.cadItem.kind === "fluid"
                                ? (root.cadItem.source !== "" ? qsTr("Extracted from %1, with %n port(s). ", "", root.cadItem.ports.length).arg(root.cadItem.source)
                                                              : qsTr("A fluid domain with %n port(s). ", "", root.cadItem.ports.length))
                                  + (root.cadItem.converted ? qsTr("Its STL is up to date.") : qsTr("The Meshing tab turns it into an STL."))
                                : !root.cadItem.meshed && ProjectManager.cadItems.some(function(item) { return item.source === root.chosen.id })
                                  ? qsTr("Kept as STEP and suppressed: its fluid domain is meshed in its place.")
                                : !root.cadItem.meshed ? qsTr("Kept as STEP and suppressed.")
                                : root.cadItem.converted ? qsTr("Kept as STEP; its STL is up to date.")
                                : qsTr("Kept as STEP. The Meshing tab turns it into an STL; Extract Fluid Domain meshes the cavity inside it instead.")
                    }
                    AppButton {
                        Layout.fillWidth: true
                        visible: root.cadItem !== undefined && root.cadItem.kind === "part" && FluidDomain.available
                        text: qsTr("Extract Fluid Domain…")
                        enabled: !MeshWorkflow.busy
                        onClicked: root.stlEditRequested("fluid-domain", root.chosen.id)
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        AppButton {
                            Layout.fillWidth: true
                            text: root.cadItem && root.cadItem.converted ? qsTr("Convert Again…") : qsTr("Convert to STL…")
                            enabled: !MeshWorkflow.busy
                            onClicked: root.stlEditRequested("convert-cad", root.chosen.id)
                        }
                        AppButton {
                            Layout.fillWidth: true
                            text: qsTr("Split by Plane…")
                            enabled: !MeshWorkflow.busy
                            onClicked: root.stlEditRequested("split-plane:cad", root.chosen.id)
                        }
                    }
                    SuppressCheckBox { geometryId: root.cadItem !== undefined ? root.chosen.id : "" }
                    GeometryRegionChoice { geometryId: root.cadItem !== undefined ? root.chosen.id : "" }
                    CadUpDirection {
                        visible: root.cadItem !== undefined && root.cadItem.kind === "part"
                        cadItem: root.cadItem
                        cadId: root.cadItem !== undefined ? root.chosen.id : ""
                    }
                    CadBodiesSection {
                        cadId: root.cadItem !== undefined && root.cadItem.kind !== "fluid" ? root.chosen.id : ""
                        visible: cadId !== ""
                        viewport: root.viewport
                        drawnAsStl: root.cadItem !== undefined && root.cadItem.converted === true
                    }
                }

                // ── A patch ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.patch !== undefined
                    spacing: 6
                    SectionTitle { title: qsTr("Patch"); Layout.topMargin: 10 }
                    Label { Layout.fillWidth: true; text: root.patch ? root.patch.name : ""; color: Style.white; font.pixelSize: 12; font.bold: true; elide: Text.ElideRight }
                    Label {
                        Layout.fillWidth: true
                        font.pixelSize: 11
                        color: Style.textColor
                        text: root.patch ? qsTr("%n surface(s) of %1", "", root.patch.parts.length).arg(root.patch.stl) : ""
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: qsTr("Type"); font.pixelSize: 11; color: Style.textColor; Layout.fillWidth: true }
                        Rectangle {
                            implicitWidth: 10
                            implicitHeight: 10
                            radius: 5
                            color: Style.patchColor(root.patch ? root.patch.type : "")
                        }
                        ComboBox {
                            implicitHeight: 28
                            Layout.preferredWidth: 110
                            font.pixelSize: 11
                            model: root.patchTypes
                            currentIndex: root.patch ? root.patchTypes.indexOf(root.patch.type) : 0
                            onActivated: MeshWorkflow.setStlPatchType(root.patch.stl, root.patch.name, currentText)
                        }
                    }
                }

                // ── The STL a section acts on ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.showsTarget
                    spacing: 6
                    SectionTitle { title: qsTr("Geometry") }
                    ComboBox {
                        Layout.fillWidth: true
                        implicitHeight: 28
                        font.pixelSize: 11
                        enabled: root.stlIds.length > 0
                        model: root.stlIds
                        currentIndex: root.stlIds.indexOf(root.splitStl)
                        onActivated: root.splitStl = currentText
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: root.stlIds.length === 0 ? qsTr("No geometry yet. Import an STL to begin.")
                                                       : qsTr("Choose it here, in the project tree, or by clicking it in the view.")
                    }
                }

                // ── Split by angle ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.showsSplit
                    spacing: 6
                    SectionTitle { title: qsTr("Feature angle"); Layout.topMargin: 6 }
                    SettingRow {
                        Layout.fillWidth: true
                        label: qsTr("Angle (degrees)")
                        hint: qsTr("Faces meeting at more than this become separate parts")
                        value: root.splitAngle
                        minimum: 0
                        onEdited: function(number) { root.splitAngle = number }
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: qsTr("Divides the STL into parts wherever its faces meet at more than this angle. Each part can then be selected on its own and named as a patch. This changes the project's copy and cannot be undone here.")
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: MeshWorkflow.stlPatches.some(function(patch) { return patch.stl === root.splitStl })
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.warningColor
                        text: qsTr("Splitting makes new parts, so this STL's patches will be removed.")
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: MeshWorkflow.hasMesh
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.warningColor
                        text: qsTr("The mesh in the case will not follow until you generate it again.")
                    }
                }

                FluidDomainPanel {
                    id: fluidPanel
                    Layout.fillWidth: true
                    visible: root.showsFluid
                    active: root.visible && root.showsFluid
                }

                SplitPlanePanel {
                    id: planePanel
                    Layout.fillWidth: true
                    visible: root.showsPlane
                    active: root.visible && root.showsPlane
                    stlIds: root.stlIds
                    stlBounds: root.bounds
                    chosen: root.chosen
                }

                StlRepairPanel {
                    id: repairPanel
                    Layout.fillWidth: true
                    visible: root.showsRepair
                    active: root.visible && root.showsRepair
                    tool: root.showsRepair ? root.tool : "check"
                    stl: root.splitStl
                    stlBounds: root.bounds[root.splitStl]
                    viewport: root.viewport
                }
            }
        }
    }

    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }

    // The section's main action
    AppButton {
        Layout.fillWidth: true
        Layout.margins: 10
        primary: true
        visible: !root.showsOwn
        text: qsTr("Create Patch… (Ctrl+P)")
        enabled: root.selectedCount > 0 && !MeshWorkflow.busy
        onClicked: root.createPatchRequested()
    }
    AppButton {
        Layout.fillWidth: true
        Layout.margins: 10
        primary: true
        visible: root.showsSplit
        text: qsTr("Split")
        enabled: root.splitStl !== "" && root.splitAngle > 0 && !MeshWorkflow.busy
        onClicked: MeshWorkflow.splitStl(root.splitStl, root.splitAngle)
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 10
        visible: root.showsFluid
        spacing: 6
        AppButton {
            Layout.fillWidth: true
            primary: !FluidDomain.hasResult
            text: FluidDomain.hasResult ? qsTr("Extract Again") : qsTr("Extract Fluid")
            enabled: fluidPanel.ready
            onClicked: FluidDomain.run()
        }
        AppButton {
            Layout.fillWidth: true
            primary: FluidDomain.hasResult
            text: FluidDomain.saved ? qsTr("Added as %1").arg(FluidDomain.fluidName)
                  : FluidDomain.updatesFluid ? qsTr("Update %1").arg(FluidDomain.fluidName) : qsTr("Add %1 to Project").arg(FluidDomain.fluidName)
            enabled: fluidPanel.ready && FluidDomain.hasResult && !FluidDomain.saved && FluidDomain.regions.length > 0
            onClicked: FluidDomain.addToProject()
        }
    }
    AppButton {
        Layout.fillWidth: true
        Layout.margins: 10
        primary: true
        visible: root.showsPlane
        text: qsTr("Split")
        enabled: planePanel.ready
        onClicked: planePanel.split()
    }
    AppButton {
        Layout.fillWidth: true
        Layout.margins: 10
        primary: true
        visible: root.showsRepair
        text: repairPanel.actionText
        enabled: repairPanel.ready
        onClicked: repairPanel.run()
    }
}
