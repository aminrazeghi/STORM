import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// cfMesh's renaming of the mesh's patches, by name, and their types
ColumnLayout {
    id: root

    readonly property var settings: MeshWorkflow.cfMesh
    readonly property var renaming: settings.renameBoundary

    spacing: 6

    SectionTitle { title: qsTr("Patch names and types") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Names and types given to the mesh's patches when it is made. Empty keeps the current one.")
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Other patches: name")
        hint: qsTr("The name of every patch not listed below. Empty keeps each name")
        kind: "text"
        value: root.renaming.defaultName
        onEdited: function(text) { MeshWorkflow.setCfMeshField("renameBoundary.defaultName", text) }
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Other patches: type")
        hint: qsTr("The type of every patch not listed below")
        kind: "choice"
        value: root.renaming.defaultType
        choices: root.settings.options.renameTypes
        emptyLabel: qsTr("Unchanged")
        onEdited: function(text) { MeshWorkflow.setCfMeshField("renameBoundary.defaultType", text) }
    }
    CfMeshEntryList {
        Layout.fillWidth: true
        path: "renameBoundary.patches"
        items: root.renaming.patches
        nameKey: "patch"
        nameLabel: qsTr("Patch")
        nameHint: qsTr("The patch as the mesh names it, or a regular expression of such names")
        addLabel: qsTr("Add renamed patch")
        defaults: ({ newName: "", type: "" })
        fields: [
            { key: "newName", label: qsTr("New name"), kind: "text", hint: qsTr("Empty keeps the name") },
            { key: "type", label: qsTr("Type"), kind: "choice", choices: root.settings.options.renameTypes, emptyLabel: qsTr("Unchanged") }
        ]
    }
}
