import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The patches of one STL, under its row in the Geometry tab
Column {
    id: root

    required property string stlId
    property var viewport: null
    signal menuRequested(var patch, var button)

    Repeater {
        model: MeshWorkflow.stlPatches.filter(function(patch) { return patch.stl === root.stlId })

        Rectangle {
            id: row
            required property var modelData
            width: root.width
            height: 28
            color: hover.hovered ? Qt.rgba(1, 1, 1, 0.05) : "transparent"

            HoverHandler { id: hover }
            TapHandler {
                onTapped: if (root.viewport) root.viewport.selectParts(row.modelData.stl, row.modelData.parts)
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 34
                anchors.rightMargin: 4
                spacing: 4
                Text {
                    Layout.fillWidth: true
                    text: row.modelData.name
                    font.pixelSize: 11
                    font.italic: row.modelData.rest
                    color: Style.white
                    elide: Text.ElideRight
                }
                Text {
                    text: row.modelData.type
                    font.pixelSize: 10
                    color: Style.textColor
                }
                ToolButton {
                    id: moreButton
                    implicitWidth: 24
                    implicitHeight: 24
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
                        color: parent.hovered ? Qt.rgba(1, 1, 1, 0.1) : "transparent"
                    }
                }
            }
        }
    }
}
