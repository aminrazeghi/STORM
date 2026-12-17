import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The entries of one cfMesh list, such as the local refinement zones. Each entry has
// a name and the fields listed in fields; a field with types shows only for those
// values of the entry's typeKey. Every change saves the whole list at path.
//
// addMode "pick": Add opens every cfMesh patch as a tick box. A tick adds the patch to the
// list and an untick removes it, and so does a click on that surface in the view, so
// the list, the tick boxes, and the view always agree. "pending": Add is not implemented
// yet, and says so.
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
    property string addMode: "pending"
    // Whether the patches to choose from are shown
    property bool picking: false

    // Emitted when the patch choice opens, so the panel can switch on what it needs
    signal pickOpened()

    spacing: 8

    function copyItems() {
        const list = []
        for (let i = 0; i < items.length; i++)
            list.push(Object.assign({}, items[i]))
        return list
    }
    function save(list) {
        MeshWorkflow.setCfMeshJson(path, JSON.stringify(list))
    }
    function changeItem(index, key, value) {
        const list = copyItems()
        list[index][key] = value
        save(list)
    }
    function removeItem(index) {
        const list = copyItems()
        list.splice(index, 1)
        save(list)
    }
    function namesInList() {
        const names = []
        for (let i = 0; i < items.length; i++)
            names.push(items[i][nameKey])
        return names
    }
    // Adds an entry named after a patch, unless the list has it already
    function addPatch(name) {
        if (namesInList().indexOf(name) >= 0)
            return
        const list = copyItems()
        const entry = Object.assign({}, defaults)
        entry[nameKey] = name
        list.push(entry)
        save(list)
    }
    function shows(field, item) {
        return !field.types || typeKey === "" || field.types.indexOf(item[typeKey]) >= 0
    }
    // Every patch of the STLs, once each
    function allPatches() {
        const names = []
        for (const surface of MeshWorkflow.cfMeshSurfaces) {
            for (const name of surface.patches) {
                if (names.indexOf(name) < 0)
                    names.push(name)
            }
        }
        return names
    }
    // Removes the entry named after a patch, if the list holds it
    function removePatch(name) {
        const names = namesInList()
        const at = names.indexOf(name)
        if (at >= 0)
            removeItem(at)
    }
    function setPatchChosen(name, chosen) {
        if (chosen)
            addPatch(name)
        else
            removePatch(name)
    }
    // A click in the view toggles the patch the surface belongs to
    function togglePatch(name) {
        setPatchChosen(name, namesInList().indexOf(name) < 0)
    }
    function setPicking(open) {
        picking = open
        MeshWorkflow.setCfMeshPickTarget(open ? path : "")
        if (open)
            pickOpened()
    }

    // A patch picked in the view goes to this list while it is being picked for
    Connections {
        target: MeshWorkflow
        function onCfMeshPatchPicked(target, patch) {
            if (target === root.path)
                root.togglePatch(patch)
        }
        function onCfMeshPickChanged() {
            if (MeshWorkflow.cfMeshPickTarget !== root.path)
                root.picking = false
        }
    }
    Component.onDestruction: {
        if (MeshWorkflow.cfMeshPickTarget === path)
            MeshWorkflow.setCfMeshPickTarget("")
    }

    AppButton {
        Layout.fillWidth: true
        visible: root.addMode === "pick"
        text: root.picking ? qsTr("Done") : root.addLabel
        onClicked: root.setPicking(!root.picking)
    }
    AppButton {
        Layout.fillWidth: true
        visible: root.addMode !== "pick"
        text: root.addLabel
        ToolTip.text: qsTr("Not implemented yet")
        ToolTip.visible: hovered
        ToolTip.delay: 200
        onClicked: {}
    }

    // Pick mode: every patch as a tick box, ticked while it is in the list
    ColumnLayout {
        visible: root.addMode === "pick" && root.picking
        Layout.fillWidth: true
        spacing: 2

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.mutedText
            text: MeshWorkflow.cfMeshSurfaces.length === 0
                  ? qsTr("No STL in the project yet. Import one in the Geometry tab.")
                  : qsTr("Tick patches here, or click a surface in the view. A click on a chosen surface removes it again.")
        }
        Repeater {
            model: root.picking ? root.allPatches() : []
            AppCheckBox {
                required property string modelData
                Layout.fillWidth: true
                text: modelData
                checked: root.namesInList().indexOf(modelData) >= 0
                onToggled: root.setPatchChosen(modelData, checked)
            }
        }
    }

    // The entries, below the choice, so the tick boxes stay in place while ticking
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
                    path: root.path + "." + entry.index + "." + modelData.key
                    onEdited: function(v) { root.changeItem(entry.index, modelData.key, v) }
                }
            }
        }
    }
}
