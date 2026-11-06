import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The entries of one cfMesh list, such as the local refinement zones. Each entry has
// a name and the fields listed in fields; a field with types shows only for those
// values of the entry's typeKey. Every change saves the whole list at path.
ColumnLayout {
    id: root

    // The settings' key of the list, such as "localRefinement"
    property string path: ""
    property var items: []
    // Each field: {key, label, hint, kind, choices, emptyLabel, types}; see CfMeshField
    property var fields: []
    property string nameKey: "name"
    property string nameLabel: qsTr("Name")
    property string nameHint: ""
    property string typeKey: ""
    // The values of a new entry, besides its name
    property var defaults: ({})
    property string addLabel: qsTr("Add")

    spacing: 8

    function copyItems() {
        const list = []
        for (let i = 0; i < items.length; i++)
            list.push(Object.assign({}, items[i]))
        return list
    }
    function changeItem(index, key, value) {
        const list = copyItems()
        list[index][key] = value
        MeshWorkflow.setCfMeshField(path, list)
    }
    function removeItem(index) {
        const list = copyItems()
        list.splice(index, 1)
        MeshWorkflow.setCfMeshField(path, list)
    }
    function addItem() {
        const list = copyItems()
        const entry = Object.assign({}, defaults)
        let number = list.length + 1
        const taken = list.map(function(item) { return item[nameKey] })
        while (taken.indexOf("zone" + number) >= 0)
            number++
        entry[nameKey] = "zone" + number
        list.push(entry)
        MeshWorkflow.setCfMeshField(path, list)
    }
    function shows(field, item) {
        return !field.types || typeKey === "" || field.types.indexOf(item[typeKey]) >= 0
    }

    Repeater {
        model: root.items
        delegate: ColumnLayout {
            id: entry
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: 4

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: entry.modelData[root.nameKey] || ""
                    font.pixelSize: 12
                    font.bold: true
                    color: Style.textColor
                    elide: Text.ElideRight
                }
                AppButton {
                    text: qsTr("Remove")
                    implicitHeight: 24
                    onClicked: root.removeItem(entry.index)
                }
            }
            TextSettingRow {
                Layout.fillWidth: true
                label: root.nameLabel
                hint: root.nameHint
                value: entry.modelData[root.nameKey] || ""
                onEdited: function(text) { root.changeItem(entry.index, root.nameKey, text) }
            }
            Repeater {
                model: root.fields
                CfMeshField {
                    required property var modelData
                    Layout.fillWidth: true
                    visible: root.shows(modelData, entry.modelData)
                    label: modelData.label
                    hint: modelData.hint || ""
                    kind: modelData.kind
                    choices: modelData.choices || []
                    emptyLabel: modelData.emptyLabel || ""
                    value: entry.modelData[modelData.key]
                    onEdited: function(v) { root.changeItem(entry.index, modelData.key, v) }
                }
            }
        }
    }
    AppButton {
        Layout.fillWidth: true
        text: root.addLabel
        onClicked: root.addItem()
    }
}
