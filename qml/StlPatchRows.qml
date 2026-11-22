import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The patches of one STL, under its row in the project tree, or its parts while it has
// none: double-clicking either renames it
Column {
    id: root

    required property string stlId
    property var viewport: null
    property var chosen: ({})
    signal chosenPatch(var patch)
    signal chosenPart(string part)
    signal menuRequested(var patch, var button)

    readonly property var patches: MeshWorkflow.stlPatches.filter(function(patch) { return patch.stl === root.stlId })
    // A file with no names (every binary one) has one part, with none to change
    readonly property var parts: {
        const parts = MeshWorkflow.stlParts[root.stlId] || []
        return patches.length > 0 || (parts.length === 1 && parts[0] === "whole") ? [] : parts
    }

    Repeater {
        model: root.parts

        PatchTableRow {
            required property string modelData
            width: root.width
            name: modelData
            badge: "PART"
            indent: 50
            editable: !MeshWorkflow.busy
            active: root.chosen.kind === "part" && root.chosen.stl === root.stlId && root.chosen.name === modelData
            onRenamed: function(newName) { MeshWorkflow.renameStlPart(root.stlId, modelData, newName) }
            onTapped: {
                if (root.viewport)
                    root.viewport.selectParts(root.stlId, [modelData])
                root.chosenPart(modelData)
            }
        }
    }

    Repeater {
        model: root.patches

        PatchTableRow {
            id: row
            required property var modelData
            width: root.width
            name: modelData.name
            badge: "PATCH"
            italic: modelData.rest
            swatch: Style.patchColor(modelData.type)
            indent: 50
            active: root.chosen.kind === "patch" && root.chosen.stl === modelData.stl && root.chosen.name === modelData.name
            onRenamed: function(newName) { MeshWorkflow.renameStlPatch(row.modelData.stl, row.modelData.name, newName) }

            onTapped: {
                if (root.viewport)
                    root.viewport.selectParts(row.modelData.stl, row.modelData.parts)
                root.chosenPatch(row.modelData)
            }

            Text {
                text: row.modelData.type
                font.pixelSize: 9
                color: Style.mutedText
            }
            ToolButton {
                id: moreButton
                implicitWidth: 22
                implicitHeight: 22
                enabled: !MeshWorkflow.busy
                ToolTip.text: qsTr("Rename, set the type, or delete")
                ToolTip.visible: hovered
                ToolTip.delay: 400
                onClicked: root.menuRequested(row.modelData, moreButton)
                contentItem: Text {
                    text: "⋮"
                    font.pixelSize: 14
                    color: Style.textColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 4
                    color: parent.hovered ? Style.hoverColor : "transparent"
                }
            }
        }
    }
}
