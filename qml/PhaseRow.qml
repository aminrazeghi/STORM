import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// One phase of a VoF region: its place in the solver's order, which can be changed, its
// material, what its fraction is: solved (α.water) or the complement of the first's, its
// viscosity model where the solver takes one per phase, and its material's values
ColumnLayout {
    id: root

    property var phase: ({})
    // Its place in the solver's order (not index, which a Repeater's delegate has of its own)
    property int position: 0
    property int count: 1
    property string collectionPath: ""
    property string materialKind: "incompressibleFluid"
    property bool removable: true
    // Its material's values shown, for the session
    property bool propertiesShown: false

    spacing: 3

    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        Text { text: (root.position + 1) + "."; color: Style.mutedText; font.pixelSize: 12 }
        Text { Layout.fillWidth: true; text: root.phase.name || ""; color: Style.white; font.pixelSize: 12; font.bold: true }
        ToolButton {
            text: "↑"; implicitWidth: 22; implicitHeight: 22; enabled: root.position > 0
            ToolTip.text: qsTr("Move up"); ToolTip.visible: hovered; ToolTip.delay: 400
            onClicked: PhysicsSetup.moveItem(root.collectionPath, root.phase.name, root.position - 1)
        }
        ToolButton {
            text: "↓"; implicitWidth: 22; implicitHeight: 22; enabled: root.position < root.count - 1
            ToolTip.text: qsTr("Move down"); ToolTip.visible: hovered; ToolTip.delay: 400
            onClicked: PhysicsSetup.moveItem(root.collectionPath, root.phase.name, root.position + 1)
        }
        ToolButton {
            text: "×"; implicitWidth: 22; implicitHeight: 22; enabled: root.removable
            onClicked: PhysicsSetup.removeItem(root.collectionPath, root.phase.name)
        }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: root.phase.fraction ? Style.accentText : Style.mutedText
        text: root.phase.fraction
              ? qsTr("Solved: %1, set in Initial Conditions").arg(PhysicsSetup.symbol(root.phase.fraction))
              : root.phase.complementOf ? qsTr("Not solved: its fraction is 1 − %1").arg(PhysicsSetup.symbol(root.phase.complementOf)) : ""
    }
    ChoiceSettingRow {
        Layout.fillWidth: true
        label: qsTr("Material")
        value: root.phase.material || ""
        choices: PhysicsSetup.materials(root.materialKind).map(function(material) { return material.name })
        onEdited: function(text) { PhysicsSetup.setValueJson(root.phase.path + "/material", JSON.stringify(text) || "") }
    }
    // Its own settings: the viscosity model, where the solver takes one per phase
    Repeater {
        model: root.phase.options || []
        ParameterField {
            required property var modelData
            Layout.fillWidth: true
            spec: modelData
        }
    }
    ToolButton {
        Layout.fillWidth: true
        implicitHeight: 22
        visible: (root.phase.properties || []).length > 0
        contentItem: Label {
            text: (root.propertiesShown ? "▾ " : "▸ ") + qsTr("Properties of %1").arg(root.phase.material || qsTr("its material"))
            font.pixelSize: 11
            color: Style.accentText
            elide: Text.ElideRight
        }
        onClicked: root.propertiesShown = !root.propertiesShown
    }
    MaterialEditor {
        Layout.fillWidth: true
        Layout.leftMargin: 10
        visible: root.propertiesShown
        ownerPath: root.phase.path || ""
        kind: root.materialKind
        name: root.phase.material || ""
        properties: root.phase.properties || []
    }
}
