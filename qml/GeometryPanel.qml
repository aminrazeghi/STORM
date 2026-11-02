import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The Geometry tab: what is selected in the view, and the STL or patch chosen in the tree
ColumnLayout {
    id: root

    required property var chosen
    required property var actorModel
    property var viewport: null
    property var bounds: ({})
    signal importRequested()
    signal createPatchRequested()
    signal stlEditRequested(string kind, string id)

    readonly property int selectedCount: viewport ? viewport.selectedParts.length : 0
    readonly property bool showsStl: chosen.kind === "stl"
    readonly property bool showsPatch: chosen.kind === "patch"
    readonly property var stlBounds: showsStl ? bounds[chosen.id] : undefined
    readonly property var patch: showsPatch ? MeshWorkflow.stlPatches.find(function(entry) {
        return entry.stl === root.chosen.stl && entry.name === root.chosen.name
    }) : undefined
    readonly property var patchTypes: ["wall", "inlet", "outlet", "symmetry", "patch"]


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
                SectionTitle { title: qsTr("Selection in the view") }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Style.textColor
                    text: root.actorModel.count === 0
                          ? qsTr("No geometry yet. Import an STL to begin.")
                          : root.selectedCount > 0
                            ? qsTr("%n surface(s) of %1 selected.", "", root.selectedCount).arg(root.viewport.selectedStl)
                            : qsTr("Click a surface in the view. Ctrl+click adds more.")
                }
                AppButton {
                    Layout.fillWidth: true
                    text: qsTr("Create Patch… (Ctrl+P)")
                    primary: root.selectedCount > 0
                    enabled: root.selectedCount > 0 && !MeshWorkflow.busy
                    onClicked: root.createPatchRequested()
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
                                { kind: "split", label: qsTr("Split by Angle…") }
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
            }
        }
    }

    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }
    AppButton {
        Layout.fillWidth: true
        Layout.margins: 10
        primary: true
        text: qsTr("Import STL… (Ctrl+I)")
        onClicked: root.importRequested()
    }
}
