import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// The instances of one addon of a region, such as its probes: each with its settings,
// added by name and removed
ColumnLayout {
    id: root

    property string addonId: ""
    property var addon: ({})
    property var patchNames: []
    property string placeholder: qsTr("Name")

    readonly property var instances: addon.instances || []
    readonly property bool single: addon.multiplicity === "single"

    spacing: 6

    Label {
        Layout.fillWidth: true
        visible: root.addon.available === false
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.warningColor
        text: qsTr("%1 does not apply to this solver.").arg(root.addon.label || root.addonId)
    }
    Repeater {
        model: root.instances
        ColumnLayout {
            id: instance
            required property var modelData
            Layout.fillWidth: true
            spacing: 2
            readonly property var values: {
                const all = {}
                for (const param of modelData.params)
                    all[param.key] = param.value
                return all
            }
            RowLayout {
                Layout.fillWidth: true
                Text { Layout.fillWidth: true; text: instance.modelData.item; color: Style.white; font.pixelSize: 12; font.bold: true }
                ToolButton {
                    text: "×"
                    implicitWidth: 22
                    implicitHeight: 22
                    onClicked: PhysicsSetup.removeItem(root.addon.collection, instance.modelData.item)
                }
            }
            Repeater {
                model: instance.modelData.params
                ParameterField {
                    required property var modelData
                    Layout.fillWidth: true
                    spec: modelData
                    siblings: instance.values
                    patchNames: root.patchNames
                    showAdvanced: true
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: root.addon.available !== false && !(root.single && root.instances.length > 0)
        TextField {
            id: nameField
            Layout.fillWidth: true
            visible: !root.single
            placeholderText: root.placeholder
            font.pixelSize: 11
        }
        AppButton {
            text: root.single ? qsTr("Add %1").arg(root.addon.label || "") : qsTr("Add")
            enabled: root.single || /^[A-Za-z_][A-Za-z0-9_]*$/.test(nameField.text)
            onClicked: {
                PhysicsSetup.addItem(root.addon.collection, root.single ? root.addonId : nameField.text)
                nameField.text = ""
            }
        }
    }
}
