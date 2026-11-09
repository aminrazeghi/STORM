import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// One field's condition on a patch, as a row: the field's name beside a bar, then its
// type, from those the patch's role allows, and that type's settings
RowLayout {
    id: root

    property var condition: ({})
    property var patchNames: []

    readonly property var choices: condition.choices || []
    readonly property var siblingValues: {
        const values = {}
        for (const param of (condition.params || []))
            values[param.key] = param.value
        return values
    }

    spacing: 8

    Text {
        Layout.preferredWidth: 58
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: 5
        text: root.condition.symbol || root.condition.field || ""
        color: Style.white
        font.pixelSize: 12
        font.bold: true
        elide: Text.ElideRight
        ToolTip.text: (root.condition.label || "") + (root.condition.unit ? " [" + root.condition.unit + "]" : "") + " — " + (root.condition.field || "")
        ToolTip.visible: fieldHover.hovered && (root.condition.label || "") !== ""
        HoverHandler { id: fieldHover }
    }
    Rectangle { Layout.fillHeight: true; implicitWidth: 2; color: Style.handleColor }
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 3
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Label { text: qsTr("Type"); font.pixelSize: 11; color: Style.textColor; Layout.preferredWidth: 60 }
            ComboBox {
                Layout.fillWidth: true
                implicitHeight: 26
                font.pixelSize: 11
                enabled: root.condition.editable !== false && root.choices.length > 1
                model: root.choices.map(function(choice) { return choice.label })
                popup.width: Math.max(width, 220)
                currentIndex: root.choices.findIndex(function(choice) { return choice.value === root.condition.type })
                onActivated: function(index) {
                    PhysicsSetup.setValueJson(root.condition.typePath, JSON.stringify(root.choices[index].value))
                }
            }
        }
        Repeater {
            model: root.condition.params || []
            ParameterField {
                required property var modelData
                Layout.fillWidth: true
                spec: modelData
                siblings: root.siblingValues
                fieldKind: root.condition.kind || ""
                patchNames: root.patchNames
            }
        }
    }
}
