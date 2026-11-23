import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// One option of a mesh converter (MeshWorkflow.meshImportFormats): a switch, a number, or
// a choice, with its hint as the tooltip
ColumnLayout {
    id: root

    // {key, type, label, hint, defaultValue, choices}
    property var option: ({})
    property var value: option.defaultValue
    signal changed(var value)

    spacing: 0

    AppCheckBox {
        Layout.fillWidth: true
        visible: root.option.type === "bool"
        text: root.option.label || ""
        checked: root.value === true
        onToggled: root.changed(checked)
        ToolTip.text: root.option.hint || ""
        ToolTip.visible: hovered && ToolTip.text !== ""
        ToolTip.delay: 500
    }
    SettingRow {
        Layout.fillWidth: true
        visible: root.option.type === "number"
        label: root.option.label || ""
        hint: root.option.hint || ""
        value: root.option.type === "number" ? Number(root.value) : 0
        onEdited: function(number) { root.changed(number) }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: root.option.type === "choice"
        spacing: 4
        Label {
            Layout.fillWidth: true
            text: root.option.label || ""
            font.pixelSize: 11
            color: Style.textColor
            elide: Text.ElideRight
        }
        ComboBox {
            Layout.preferredWidth: 110
            implicitHeight: 26
            font.pixelSize: 11
            model: root.option.choices || []
            currentIndex: Math.max(0, model.indexOf(String(root.value)))
            onActivated: root.changed(currentText)
            ToolTip.text: root.option.hint || ""
            ToolTip.visible: hovered && ToolTip.text !== ""
            ToolTip.delay: 500
        }
    }
}
