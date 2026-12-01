import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// One region of a multi-region mesh in the Location section: its colour (as its point in
// the view), name, fluid or solid, and its point; clicking it gives its point the arrows
Rectangle {
    id: root

    required property var region
    readonly property bool active: MeshWorkflow.activeRegion === region.index
    readonly property bool isDefault: region.index < 0

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 10
    radius: 4
    color: active ? Qt.rgba(Style.highlightColor.r, Style.highlightColor.g, Style.highlightColor.b, 0.14) : "transparent"
    border.color: active ? Style.highlightColor : Style.handleColor
    opacity: region.meshed ? 1 : 0.6

    TapHandler { onTapped: MeshWorkflow.activeRegion = root.region.index }

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 5
        spacing: 4
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Rectangle { implicitWidth: 12; implicitHeight: 12; radius: 6; color: root.region.color }
            TextField {
                Layout.fillWidth: true
                text: root.region.name
                font.pixelSize: 12
                selectByMouse: true
                onEditingFinished: if (text !== root.region.name) MeshWorkflow.setMeshRegionValue(root.region.index, "name", text)
            }
            ComboBox {
                implicitWidth: 80
                model: [qsTr("Fluid"), qsTr("Solid")]
                currentIndex: root.region.type === "solid" ? 1 : 0
                onActivated: function(index) { MeshWorkflow.setMeshRegionValue(root.region.index, "type", index === 1 ? "solid" : "fluid") }
            }
            ToolButton {
                visible: !root.isDefault
                text: "✕"
                implicitWidth: 24
                onClicked: MeshWorkflow.removeMeshRegion(root.region.index)
                ToolTip.text: qsTr("Remove this region")
                ToolTip.visible: hovered
                ToolTip.delay: 500
            }
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 10
            color: root.region.hasLocation ? Style.mutedText : Style.warningColor
            text: !root.region.hasLocation ? qsTr("No point yet: inside %1, which needs a closed surface. Choose this region and set its point.").arg(root.region.geometry)
                  : (root.region.geometry !== "" ? qsTr("Inside %1. ").arg(root.region.geometry) : root.isDefault ? qsTr("The point above. ") : "")
                    + "(" + root.region.location.map(function(value) { return Number(Number(value).toPrecision(5)) }).join("  ") + ")"
                    + (root.region.meshed ? "" : qsTr("  — not meshed"))
        }
        AppCheckBox {
            visible: root.isDefault
            text: qsTr("Mesh this region")
            checked: root.region.kept
            onToggled: MeshWorkflow.setMeshRegionValue(-1, "kept", checked)
        }
    }
}
