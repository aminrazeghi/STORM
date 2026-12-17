import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import QtQuick.Layouts
import MeshWorkflow
import "."

// One patch in the Snappy panel. Its icons open its refinement and layers below it.
ColumnLayout {
    id: root

    required property var patch
    // The cell size at a refinement level, in metres; empty without a domain
    property var sizeAt: function(level) { return "" }
    // "refine", "layers", or empty
    property string open: ""
    signal openRequested(string kind)
    signal renameStlRequested(string id, string newId)

    component PatchIcon: ToolButton {
        id: button
        property bool selected: false
        property bool applied: false
        implicitWidth: 26
        implicitHeight: 26
        padding: 3
        icon.width: 18
        icon.height: 18
        icon.color: applied ? Style.highlightColor : Style.textColor
        ToolTip.visible: hovered
        ToolTip.delay: 400
        background: Rectangle {
            radius: 3
            color: button.selected ? Style.accentBackground : button.hovered ? Style.hoverColor : "transparent"
            border.color: button.selected ? Style.highlightColor : "transparent"
        }
    }

    spacing: 0

    function rename(newName) {
        if (patch.kind === "side")
            MeshWorkflow.renameBlockPatch(patch.name, newName)
        else if (patch.kind === "stl")
            renameStlRequested(patch.stl, newName)
        else
            MeshWorkflow.renameStlPatch(patch.stl, patch.name, newName)
    }

    PatchTableRow {
        Layout.fillWidth: true
        name: root.patch.name
        badge: root.patch.kind === "side" ? "BOX" : "STL"
        active: root.open !== ""
        onRenamed: function(newName) { root.rename(newName) }

        PatchIcon {
            // Keeps the columns lined up: a side of the block is not a surface
            opacity: root.patch.refinable ? 1 : 0
            enabled: root.patch.refinable
            icon.source: "../icons/patch-refinement.svg"
            selected: root.open === "refine"
            applied: root.patch.refine
            ToolTip.text: qsTr("Refinement of this patch")
            onClicked: root.openRequested("refine")
        }
        PatchIcon {
            icon.source: "../icons/patch-layers.svg"
            selected: root.open === "layers"
            applied: root.patch.layersOn
            ToolTip.text: root.patch.layersOn ? qsTr("Boundary layers on this patch") : qsTr("Give this patch boundary layers")
            onClicked: root.openRequested("layers")
        }
    }

    Rectangle {
        Layout.fillWidth: true
        visible: root.open !== ""
        implicitHeight: options.implicitHeight + 12
        color: Style.panelAltColor

        RowLayout {
            id: options
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 6
            spacing: 6

            IconImage {
                Layout.alignment: Qt.AlignTop
                sourceSize: Qt.size(16, 16)
                color: Style.highlightColor
                source: root.open === "layers" ? "../icons/patch-layers.svg" : "../icons/patch-refinement.svg"
            }
            Rectangle {
                Layout.fillHeight: true
                implicitWidth: 2
                color: Style.handleColor
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                visible: root.open === "refine"

                RowLayout {
                    Label { Layout.fillWidth: true; text: qsTr("Refinement min"); font.pixelSize: 11; color: Style.textColor; elide: Text.ElideRight }
                    StepField {
                        value: root.patch.levelMin
                        path: "mesh/snappyHexMesh"
                        pointer: "patchMesh/" + root.patch.name + "/levelMin"
                        onEdited: function(number) { MeshWorkflow.setPatchLevel(root.patch.name, "min", number) }
                    }
                }
                RowLayout {
                    Label { Layout.fillWidth: true; text: qsTr("Refinement max"); font.pixelSize: 11; color: Style.textColor; elide: Text.ElideRight }
                    StepField {
                        value: root.patch.levelMax
                        path: "mesh/snappyHexMesh"
                        pointer: "patchMesh/" + root.patch.name + "/levelMax"
                        onEdited: function(number) { MeshWorkflow.setPatchLevel(root.patch.name, "max", number) }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    wrapMode: Text.Wrap
                    font.pixelSize: 10
                    color: Style.mutedText
                    text: root.sizeAt(0) === "" ? ""
                          : qsTr("Cells of %1 m to %2 m on this patch").arg(root.sizeAt(root.patch.levelMin))
                            .arg(root.sizeAt(Math.max(root.patch.levelMin, root.patch.levelMax)))
                }
                AppButton {
                    Layout.fillWidth: true
                    implicitHeight: 24
                    font.pixelSize: 10
                    visible: root.patch.refine
                    text: qsTr("Use the Project's Levels")
                    onClicked: MeshWorkflow.resetPatchLevels(root.patch.name)
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                visible: root.open === "layers"

                RowLayout {
                    Label { Layout.fillWidth: true; text: qsTr("Layers"); font.pixelSize: 11; color: Style.textColor; elide: Text.ElideRight }
                    StepField {
                        maximum: 100
                        value: root.patch.layers
                        path: "mesh/snappyHexMesh"
                        pointer: "patchMesh/" + root.patch.name + "/layers"
                        onEdited: function(number) { MeshWorkflow.setPatchLayers(root.patch.name, number) }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.pixelSize: 10
                    color: Style.mutedText
                    text: root.patch.layers > 0 ? qsTr("Grows %1 layers. 0 for none; thickness and expansion are under Advanced.").arg(root.patch.layers)
                                                : qsTr("No layers on this patch.")
                }
                AppButton {
                    Layout.fillWidth: true
                    implicitHeight: 24
                    font.pixelSize: 10
                    visible: root.patch.layersOwn
                    text: qsTr("Use the Project's Layers")
                    onClicked: MeshWorkflow.resetPatchLayers(root.patch.name)
                }
            }
        }
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Style.handleColor
        }
    }
}
