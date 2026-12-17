import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

import MeshWorkflow

// Mesh Quality's Merge Patches, for a mesh split into regions: snappyHexMesh leaves a few
// faces under another geometry's patch names where surfaces nearly touch. Small walls
// join their region's walls, or patches chosen by hand join one; both are kept with the
// project and done again after each split (createPatch)
ColumnLayout {
    id: root

    readonly property var merging: MeshWorkflow.patchMerging
    readonly property var regions: merging.regions || []
    property string region: regions.length > 0 ? regions[0].name : ""
    property var ticked: ({})
    readonly property var regionPatches: {
        // Interfaces between regions cannot be merged, so they are not offered
        for (const entry of regions)
            if (entry.name === region)
                return entry.patches.filter(function(patch) { return !patch.interface })
        return []
    }
    readonly property var tickedNames: regionPatches.filter(function(patch) { return root.ticked[patch.name] === true })
                                                    .map(function(patch) { return patch.name })
    onRegionChanged: ticked = ({})
    onRegionsChanged: {
        if (!regions.some(function(entry) { return entry.name === root.region }))
            region = regions.length > 0 ? regions[0].name : ""
        ticked = ({})
    }

    function faceText(count) {
        return Number(count).toLocaleString(Qt.locale(), "f", 0)
    }

    spacing: 6

    SectionTitle { Layout.topMargin: 6; title: qsTr("Merge Patches") }

    AppCheckBox {
        Layout.fillWidth: true
        text: qsTr("Merge small wall patches into walls")
        checked: root.merging.enabled === true
        onToggled: MeshWorkflow.setMergeSmallWalls(checked, root.merging.faces)
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 24
        spacing: 6
        Label { text: qsTr("Below"); font.pixelSize: 11; color: Style.textColor }
        NumberField {
            Layout.preferredWidth: 70
            integer: true
            value: root.merging.faces || 100
            evaluates: false
            onEdited: function(value) { MeshWorkflow.setMergeSmallWalls(root.merging.enabled === true, value) }
        }
        Label { text: qsTr("faces"); font.pixelSize: 11; color: Style.textColor }
        Item { Layout.fillWidth: true }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("Walls with fewer faces, and no condition of their own, join their region's walls after each split. Interfaces, inlets, and outlets are never merged.")
    }
    // What Merge Now would do on the mesh there is
    Repeater {
        model: root.merging.due || []
        Label {
            required property var modelData
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: qsTr("%1: %2 into %3").arg(modelData.region).arg(modelData.patches.join(", ")).arg(modelData.into)
        }
    }
    AppButton {
        Layout.fillWidth: true
        visible: root.merging.split === true
        enabled: (root.merging.due || []).length > 0 && !MeshWorkflow.busy
        text: (root.merging.due || []).length > 0 ? qsTr("Merge Now") : qsTr("Nothing to Merge")
        onClicked: MeshWorkflow.mergePatchesNow()
    }

    // By hand: patches of one region into one
    Label {
        Layout.topMargin: 6
        visible: root.regions.length > 0
        text: qsTr("Merge by hand")
        font.pixelSize: 11
        font.bold: true
        color: Style.textColor
    }
    UnitButtonRow {
        Layout.fillWidth: true
        visible: root.regions.length > 1
        units: root.regions.map(function(entry) { return { id: entry.name, label: entry.name } })
        current: root.region
        onChosen: function(id) { root.region = id }
    }
    Repeater {
        model: root.regionPatches
        RowLayout {
            id: patchLine
            required property var modelData
            Layout.fillWidth: true
            spacing: 4
            AppCheckBox {
                Layout.fillWidth: true
                text: patchLine.modelData.name
                checked: root.ticked[patchLine.modelData.name] === true
                onToggled: {
                    const copy = Object.assign({}, root.ticked)
                    copy[patchLine.modelData.name] = checked
                    root.ticked = copy
                }
                ToolTip.visible: hovered && patchLine.modelData.conditions
                ToolTip.delay: 400
                ToolTip.text: qsTr("● Has conditions of its own in Boundary Conditions, which the patch it is merged into does not keep.")
            }
            Label {
                text: (patchLine.modelData.conditions ? "● " : "") + patchLine.modelData.type
                font.pixelSize: 9
                color: patchLine.modelData.small ? Style.warningColor : Style.mutedText
            }
            Label {
                Layout.preferredWidth: 56
                horizontalAlignment: Text.AlignRight
                text: root.faceText(patchLine.modelData.faces)
                font.pixelSize: 9
                color: Style.mutedText
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: root.regions.length > 0
        spacing: 6
        Label { text: qsTr("Into"); font.pixelSize: 11; color: Style.textColor }
        TextField {
            id: intoField
            Layout.fillWidth: true
            text: "walls"
            font.pixelSize: 11
            implicitHeight: 26
            selectByMouse: true
            color: Style.white
            background: Rectangle { radius: 4; color: Style.fieldColor; border.color: intoField.activeFocus ? Style.highlightColor : Style.handleColor }
        }
    }
    AppButton {
        Layout.fillWidth: true
        visible: root.regions.length > 0
        enabled: root.tickedNames.length > 0 && intoField.text.trim().length > 0 && !MeshWorkflow.busy
        text: root.tickedNames.length > 0 ? (root.tickedNames.length === 1 ? qsTr("Merge %1 into %2").arg(root.tickedNames[0])
                                                                       : qsTr("Merge %1 Patches into %2").arg(root.tickedNames.length))
                                              .arg(intoField.text.trim())
                                          : qsTr("Tick Patches to Merge")
        onClicked: {
            if (MeshWorkflow.mergeMeshPatches(root.region, root.tickedNames, intoField.text.trim()))
                root.ticked = ({})
        }
    }

    // Kept with the project: done again after each split
    Repeater {
        model: root.merging.saved || []
        RowLayout {
            id: savedLine
            required property var modelData
            required property int index
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 10
                color: Style.mutedText
                text: qsTr("After each split, %1: %2 into %3").arg(savedLine.modelData.region)
                          .arg(savedLine.modelData.patches.join(", ")).arg(savedLine.modelData.into)
            }
            ToolButton {
                implicitWidth: 20
                implicitHeight: 20
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: qsTr("Stop doing this merge after a split (the mesh stays as it is)")
                onClicked: MeshWorkflow.forgetPatchMerge(savedLine.index)
                contentItem: Text { text: "✕"; font.pixelSize: 11; color: Style.errorColor; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
            }
        }
    }
}
