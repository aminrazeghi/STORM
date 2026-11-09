import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The Geometry tab: what is selected in the view and the STL or patch chosen in the
// tree, or a section acting on one STL: extracting its fluid domain, splitting it by
// angle, or a repair
ColumnLayout {
    id: root

    required property var chosen
    required property var actorModel
    property var viewport: null
    property var bounds: ({})
    // The settings of an extraction undone, to change and run again
    function restoreFluidDomain(settings) { fluidPanel.restore(settings) }
    // "surfaces", "fluid-domain", "split", "check", "clean", or "subset"
    property string tool: "surfaces"
    signal createPatchRequested()
    signal stlEditRequested(string kind, string id)

    readonly property int selectedCount: viewport ? viewport.selectedParts.length : 0
    readonly property bool showsSplit: tool === "split"
    readonly property bool showsRepair: ["check", "clean", "subset"].indexOf(tool) >= 0
    readonly property bool showsFluid: tool === "fluid-domain"
    // Sections that act on one STL, chosen at their top
    readonly property bool showsTarget: showsSplit || showsRepair || showsFluid
    readonly property bool showsStl: !showsTarget && chosen.kind === "stl"
    readonly property bool showsPatch: !showsTarget && chosen.kind === "patch"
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
    onChosenChanged: followStl(chosen.kind === "patch" || chosen.kind === "part" ? chosen.stl : chosen.id)
    onStlIdsChanged: {
        if (stlIds.indexOf(splitStl) < 0)
            splitStl = stlIds.length > 0 ? stlIds[0] : ""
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
                    visible: !root.showsTarget
                    spacing: 6
                    SectionTitle { title: qsTr("Selection in the view") }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: root.actorModel.count === 0
                              ? qsTr("No geometry yet. Import an STL to begin.")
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
                    AdvancedSection {
                        Repeater {
                            model: [
                                { kind: "scale", label: qsTr("Scale…") },
                                { kind: "translate", label: qsTr("Translate…") },
                                { kind: "rotate", label: qsTr("Rotate…") },
                                { kind: "fluid-domain", label: qsTr("Extract Fluid Domain…") },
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
                    stl: root.splitStl
                    stlBounds: root.bounds[root.splitStl]
                    viewport: root.viewport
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
        visible: !root.showsTarget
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
    AppButton {
        Layout.fillWidth: true
        Layout.margins: 10
        primary: true
        visible: root.showsFluid
        text: MeshWorkflow.busy && fluidPanel.active ? qsTr("Extracting…") : qsTr("Extract Fluid Domain")
        enabled: fluidPanel.ready
        onClicked: fluidPanel.run()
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
