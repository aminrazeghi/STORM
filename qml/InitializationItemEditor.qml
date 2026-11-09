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

    spacing: 3

    RowLayout {
        Layout.fillWidth: true
        Text { Layout.fillWidth: true; text: root.item.name || ""; color: Style.white; font.pixelSize: 12; font.bold: true }
        ToolButton { text: "×"; implicitWidth: 22; implicitHeight: 22; onClicked: PhysicsSetup.removeItem(root.itemsPath, root.item.name) }
    }
    SelectorField {
        Layout.fillWidth: true
        title: qsTr("Where")
        selector: root.item.selector && root.item.selector.type ? root.item.selector : null
        onEdited: function(selector) { PhysicsSetup.setValueJson(root.item.path + "/selector", JSON.stringify(selector) || "") }
    }
    Repeater {
        model: root.fieldNames.filter(function(name) { return name.indexOf("alpha") === 0 || root.item.values[name] !== undefined })
        SettingRow {
            required property string modelData
            Layout.fillWidth: true
            label: modelData
            value: root.item.values && root.item.values[modelData] !== undefined ? Number(root.item.values[modelData]) : 0
            onEdited: function(number) { PhysicsSetup.setValueJson(root.item.path + "/values/" + modelData, JSON.stringify(number) || "") }
        }
    }
}
