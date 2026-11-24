import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// One setFields region: where it is, and the value of each field it sets
ColumnLayout {
    id: root

    property var item: ({})
    property string itemsPath: ""
    property var fieldNames: []
    // The region's fields, with their starting values: a fraction this region does not
    // set keeps its starting value there
    property var fields: []
    // Whether its arrows show in the view; choosing it there asks for them
    property bool chosen: false
    // The mesh's bounds, where a new shape starts
    property var bounds: [0, 1, 0, 1, 0, 1]
    property real step: 0
    signal chooseRequested()
    function startingValue(name) {
        const field = fields.find(function(candidate) { return candidate.name === name })
        return field ? Number(field.value) || 0 : 0
    }

    spacing: 3

    RowLayout {
        Layout.fillWidth: true
        Rectangle { implicitWidth: 3; Layout.fillHeight: true; radius: 1; color: root.chosen ? Style.accentText : "transparent" }
        Text {
            Layout.fillWidth: true
            text: root.item.name || ""
            color: root.chosen ? Style.accentText : Style.white
            font.pixelSize: 12
            font.bold: true
            TapHandler { onTapped: root.chooseRequested() }
        }
        Text {
            visible: !root.chosen && root.item.selector !== undefined && root.item.selector.type !== undefined
            text: qsTr("Edit in view")
            color: Style.accentText
            font.pixelSize: 10
            font.underline: true
            TapHandler { onTapped: root.chooseRequested() }
        }
        ToolButton { text: "×"; implicitWidth: 22; implicitHeight: 22; onClicked: PhysicsSetup.removeItem(root.itemsPath, root.item.name) }
    }
    SelectorField {
        Layout.fillWidth: true
        title: qsTr("Where")
        bounds: root.bounds
        step: root.step
        selector: root.item.selector && root.item.selector.type ? root.item.selector : null
        onEdited: function(selector) {
            root.chooseRequested()
            PhysicsSetup.setValueJson(root.item.path + "/selector", JSON.stringify(selector) || "")
        }
    }
    Repeater {
        model: root.fieldNames.filter(function(name) { return name.indexOf("alpha") === 0 || root.item.values[name] !== undefined })
        SettingRow {
            required property string modelData
            readonly property bool set: root.item.values !== undefined && root.item.values[modelData] !== undefined
            Layout.fillWidth: true
            label: PhysicsSetup.symbol(modelData)
            hint: set ? "" : qsTr("Not set here: the starting value, from Initial values above")
            value: set ? Number(root.item.values[modelData]) : root.startingValue(modelData)
            onEdited: function(number) { PhysicsSetup.setValueJson(root.item.path + "/values/" + modelData, JSON.stringify(number) || "") }
        }
    }
}
