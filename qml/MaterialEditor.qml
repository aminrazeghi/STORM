import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// The material of a region or a phase: its properties, which the database (Ryujin's
// starter materials, such as air and water) fills in; changing a starter material's
// property makes a copy of the user's
ColumnLayout {
    id: root

    // regions/<r>, or a phase's item path
    property string ownerPath: ""
    property string kind: ""
    property string name: ""
    property var properties: []

    readonly property var materials: kind !== "" ? PhysicsSetup.materials(kind) : []
    // Ryujin's own materials of the kind: air and water for a fluid
    readonly property var database: materials.filter(function(material) { return !material.user })

    spacing: 4

    // The values in use, and where they came from; the database fills them in at once
    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Label {
            Layout.fillWidth: true
            text: qsTr("Values of %1").arg(root.name || qsTr("the material"))
            font.pixelSize: 11
            color: Style.textColor
            elide: Text.ElideRight
        }
        AppButton {
            id: databaseButton
            text: qsTr("From Database ▾")
            implicitHeight: 26
            enabled: root.database.length > 0
            onClicked: databaseMenu.popup(databaseButton, 0, databaseButton.height)
        }
        Menu {
            id: databaseMenu
            Repeater {
                model: root.database
                MenuItem {
                    required property var modelData
                    text: modelData.name
                    checkable: true
                    checked: modelData.name === root.name
                    onTriggered: PhysicsSetup.setValueJson(root.ownerPath + "/material", JSON.stringify(modelData.name))
                }
            }
        }
    }
    Repeater {
        model: root.properties
        ParameterField {
            required property var modelData
            Layout.fillWidth: true
            spec: modelData
            writes: false
            onEdited: function(value) { PhysicsSetup.setMaterialProperty(root.ownerPath, modelData.key, value) }
        }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("Changing a value makes the material this project's own; the database's stays as it is.")
    }
}
