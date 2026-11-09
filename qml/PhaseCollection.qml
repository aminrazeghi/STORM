import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// A collection of the region, such as phases: each item's material, and the settings of
// each pair, such as surface tension
ColumnLayout {
    id: root

    property var collection: ({})
    property string newName: ""

    spacing: 6

    SectionTitle { title: root.collection.name === "phases" ? qsTr("Phases") : root.collection.name }
    Repeater {
        model: root.collection.items || []
        ColumnLayout {
            id: phase
            required property var modelData
            Layout.fillWidth: true
            spacing: 3
            RowLayout {
                Layout.fillWidth: true
                Text { Layout.fillWidth: true; text: phase.modelData.name; color: Style.white; font.pixelSize: 12; font.bold: true }
                ToolButton { text: "×"; implicitWidth: 22; implicitHeight: 22; onClicked: PhysicsSetup.removeItem(root.collection.path, phase.modelData.name) }
            }
            ChoiceSettingRow {
                Layout.fillWidth: true
                label: qsTr("Material")
                value: phase.modelData.material
                choices: PhysicsSetup.materials("incompressibleFluid").map(function(material) { return material.name })
                onEdited: function(text) { PhysicsSetup.setValueJson(phase.modelData.path + "/material", JSON.stringify(text) || "") }
            }
        }
    }
    Repeater {
        model: root.collection.pairs || []
        ColumnLayout {
            id: pair
            required property var modelData
            Layout.fillWidth: true
            Text { text: pair.modelData.pair.replace("+", " and "); color: Style.textColor; font.pixelSize: 11 }
            Repeater {
                model: Object.keys(pair.modelData.values)
                SettingRow {
                    required property string modelData
                    Layout.fillWidth: true
                    label: modelData === "sigma" ? qsTr("Surface tension (N/m)") : modelData
                    value: Number(pair.modelData.values[modelData]) || 0
                    onEdited: function(number) { PhysicsSetup.setValueJson(pair.modelData.path + "/" + modelData, JSON.stringify(number) || "") }
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        TextField { id: nameField; Layout.fillWidth: true; placeholderText: qsTr("Phase name, e.g. water"); font.pixelSize: 11 }
        AppButton {
            text: qsTr("Add")
            enabled: /^[A-Za-z_][A-Za-z0-9_]*$/.test(nameField.text)
            onClicked: { PhysicsSetup.addItem(root.collection.path, nameField.text); nameField.text = "" }
        }
    }
}
