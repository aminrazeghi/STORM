import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The patches of one STL, under its row in the project tree
Column {
    id: root

    required property string stlId
    property var viewport: null
    property var chosen: ({})
    signal chosenPatch(var patch)
    signal menuRequested(var patch, var button)

    Repeater {
        model: MeshWorkflow.stlPatches.filter(function(patch) { return patch.stl === root.stlId })

        PatchTableRow {
            id: row
            required property var modelData
            width: root.width
            name: modelData.name
            badge: "PATCH"
            italic: modelData.rest
            swatch: Style.patchColor(modelData.type)
            indent: 22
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
