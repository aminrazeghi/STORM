import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// Each field's uniform starting value, and, for a solver that initialises with
// setFields, regions of the domain given other values, such as a column of water
ColumnLayout {
    id: root

    property var view: ({})
    readonly property bool usesSetFields: view.initializationTool === "setFields"
    readonly property string itemsPath: (view.path || "") + "/initialization"

    spacing: 6

    SectionTitle { title: qsTr("Initial values") }
    Repeater {
        // Not a field computed from others, nor one the solver starts from another (p_rgh)
        model: (root.view.fields || []).filter(function(field) { return !field.derived && !field.initialFrom })
        ParameterField {
            required property var modelData
            Layout.fillWidth: true
            spec: ({ key: modelData.name, label: modelData.symbol, unit: modelData.unit, type: "fieldValue",
                     value: modelData.value, path: modelData.path })
            fieldKind: modelData.kind
        }
    }

    SectionTitle { title: qsTr("Regions set differently"); visible: root.usesSetFields; Layout.topMargin: 6 }
    Label {
        Layout.fillWidth: true
        visible: root.usesSetFields
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("setFields gives the cells in each region other values before the run.")
    }
    Repeater {
        model: root.usesSetFields ? (root.view.initialization || []) : []
        InitializationItemEditor {
            required property var modelData
            Layout.fillWidth: true
            item: modelData
            itemsPath: root.itemsPath
            fieldNames: (root.view.fields || []).map(function(field) { return field.name })
        }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: root.usesSetFields
        TextField { id: itemName; Layout.fillWidth: true; placeholderText: qsTr("Region name, e.g. waterColumn"); font.pixelSize: 11 }
        AppButton {
            text: qsTr("Add")
            enabled: /^[A-Za-z_][A-Za-z0-9_]*$/.test(itemName.text)
            onClicked: { PhysicsSetup.addItem(root.itemsPath, itemName.text); itemName.text = "" }
        }
    }
}
