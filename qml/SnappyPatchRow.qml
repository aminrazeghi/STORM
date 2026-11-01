import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// One patch in the Snappy panel, with the buttons for its own refinement and layers
ColumnLayout {
    id: root

    required property var patch
    property bool layersAvailable: false

    component Toggle: Button {
        id: toggle
        implicitWidth: 46
        implicitHeight: 22
        padding: 0
        font.pixelSize: 10
        checkable: true
        contentItem: Text {
            text: toggle.text
            font: toggle.font
            color: toggle.checked ? Style.backgroundColor : Style.textColor
            opacity: toggle.enabled ? 1 : 0.4
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 3
            color: toggle.checked ? Style.highlightColor : Style.consoleBackground
            border.color: Style.panelColor
        }
    }

    spacing: 2

    RowLayout {
        Layout.fillWidth: true
        spacing: 3
        Label {
            id: nameLabel
            Layout.fillWidth: true
            text: root.patch.name
            font.pixelSize: 11
            color: Style.textColor
            elide: Text.ElideRight
            ToolTip.text: root.patch.stl !== ""
                          ? qsTr("%1: %2, on %3").arg(root.patch.name).arg(root.patch.type).arg(root.patch.stl)
                          : qsTr("%1: a side of the domain").arg(root.patch.name)
            ToolTip.visible: nameHover.hovered
            ToolTip.delay: 500
            HoverHandler { id: nameHover }
        }
        Toggle {
            text: qsTr("Refine")
            enabled: root.patch.refinable
            checked: root.patch.refine
            onClicked: MeshWorkflow.setPatchRefined(root.patch.name, checked)
        }
        Toggle {
            text: qsTr("Layers")
            enabled: root.layersAvailable
            checked: root.layersAvailable && root.patch.layersOn
            onClicked: MeshWorkflow.setPatchLayersEnabled(root.patch.name, checked)
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        visible: root.patch.refine
        spacing: 4
        Label { Layout.fillWidth: true; text: qsTr("Level min, max"); font.pixelSize: 11; color: Style.textColor; elide: Text.ElideRight }
        NumberField {
            Layout.preferredWidth: 36
            integer: true; minimum: 0
            value: root.patch.levelMin
            onEdited: function(number) { MeshWorkflow.setPatchLevel(root.patch.name, "min", number) }
        }
        NumberField {
            Layout.preferredWidth: 36
            integer: true; minimum: 0
            value: root.patch.levelMax
            onEdited: function(number) { MeshWorkflow.setPatchLevel(root.patch.name, "max", number) }
        }
    }
    SettingRow {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        visible: root.layersAvailable && root.patch.layersOn
        label: qsTr("Layers")
        integer: true
        value: root.patch.layers
        onEdited: function(number) { MeshWorkflow.setPatchLayers(root.patch.name, number) }
    }
}
