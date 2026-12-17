import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// A collection of the region, such as phases: each item's material, and the settings of
// each pair, such as surface tension
ColumnLayout {
    id: root

    property var collection: ({})
    property string newName: ""

    spacing: 6

    readonly property var items: root.collection.items || []
    readonly property int maximum: root.collection.max !== undefined ? root.collection.max : -1
    readonly property bool everyFraction: items.length > 0 && items.every(function(item) { return item.fraction })

    SectionTitle { title: root.collection.name === "phases" ? qsTr("Phases") : root.collection.name }
    Label {
        Layout.fillWidth: true
        visible: root.collection.name === "phases" && root.items.length > 0
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: root.everyFraction
              ? qsTr("Each phase's fraction is solved, and in every cell they sum to 1: where one phase fills the domain, give it 1 in Initial Conditions, and at an opening give the phase that flows back in 1.")
              : qsTr("The solver solves the first phase's fraction; the second's is 1 minus it. The arrows change which comes first.")
    }
    Repeater {
        model: root.items
        PhaseRow {
            required property var modelData
            required property int index
            Layout.fillWidth: true
            phase: modelData
            position: index
            count: root.items.length
            collectionPath: root.collection.path
            materialKind: root.collection.materialKind || "incompressibleFluid"
            removable: root.items.length > (root.collection.min || 0)
        }
    }
    Repeater {
        model: root.collection.pairs || []
        ColumnLayout {
            id: pair
            required property var modelData
            Layout.fillWidth: true
            Text { text: pair.modelData.pair.replace("+", " and "); color: Style.textColor; font.pixelSize: 11 }
            Repeater {
                model: Object.keys(pair.modelData.values)
                SettingRow {
                    required property string modelData
                    Layout.fillWidth: true
                    label: modelData === "sigma" ? qsTr("Surface tension (N/m)") : modelData
                    value: Number(pair.modelData.values[modelData]) || 0
                    path: pair.modelData.path + "/" + modelData
                    unit: modelData === "sigma" ? "N/m" : ""
                    onEdited: function(number) { PhysicsSetup.setValueJson(pair.modelData.path + "/" + modelData, JSON.stringify(number) || "") }
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: nameField
            Layout.fillWidth: true
            placeholderText: qsTr("Phase name, e.g. water")
            font.pixelSize: 11
            onAccepted: addButton.add()
        }
        AppButton {
            id: addButton
            function add() {
                if (!enabled)
                    return
                PhysicsSetup.addItem(root.collection.path, nameField.text)
                nameField.text = ""
            }
            text: qsTr("Add")
            enabled: /^[A-Za-z_][A-Za-z0-9_]*$/.test(nameField.text) && (root.maximum < 0 || root.items.length < root.maximum)
            onClicked: add()
        }
    }
}
