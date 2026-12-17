import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// One setFields region, as a card: its colour (the view's: its main phase's), name,
// where it is, and the value of each field it sets
Rectangle {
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
    property var up: [0, 0, 1]
    signal chooseRequested()
    function startingValue(name) {
        const field = fields.find(function(candidate) { return candidate.name === name })
        return field ? Number(field.value) || 0 : 0
    }

    // A velocity of its own, such as a falling drop's; unset, the starting velocity
    readonly property bool hasVelocity: root.fieldNames.indexOf("U") >= 0
    readonly property bool velocitySet: root.item.values !== undefined && root.item.values["U"] !== undefined
    readonly property color regionColour: root.item.colour || Style.accentText

    implicitHeight: body.implicitHeight + 16
    radius: 6
    color: Style.panelAltColor
    border.width: root.chosen ? 2 : 1
    border.color: root.chosen ? root.regionColour : Style.handleColor

    // A press anywhere on the card chooses it, so its arrows show in the view
    TapHandler { gesturePolicy: TapHandler.DragThreshold; onTapped: root.chooseRequested() }

    ColumnLayout {
        id: body
        anchors.fill: parent
        anchors.margins: 8
        spacing: 3

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            // The colour the view draws it in
            Rectangle {
                implicitWidth: 12
                implicitHeight: 12
                radius: 6
                color: root.regionColour
                border.width: 1
                border.color: Qt.rgba(0, 0, 0, 0.35)
            }
            Text {
                Layout.fillWidth: true
                text: root.item.name || ""
                color: Style.white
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
            up: root.up
            path: root.item.path ? root.item.path + "/selector" : ""
            selector: root.item.selector && root.item.selector.type ? root.item.selector : null
            onEdited: function(selector) {
                root.chooseRequested()
                PhysicsSetup.setValueJson(root.item.path + "/selector", JSON.stringify(selector) || "")
            }
        }
        Repeater {
            model: root.fieldNames.filter(function(name) { return name.indexOf("alpha") === 0 || (name !== "U" && root.item.values[name] !== undefined) })
            SettingRow {
                required property string modelData
                readonly property bool set: root.item.values !== undefined && root.item.values[modelData] !== undefined
                Layout.fillWidth: true
                label: PhysicsSetup.symbol(modelData)
                hint: set ? "" : qsTr("Not set here: the starting value, from Initial values above")
                path: root.item.path ? root.item.path + "/values/" + modelData : ""
                value: set ? Number(root.item.values[modelData]) : root.startingValue(modelData)
                onEdited: function(number) { PhysicsSetup.setValueJson(root.item.path + "/values/" + modelData, JSON.stringify(number) || "") }
            }
        }
        AppCheckBox {
            visible: root.hasVelocity
            text: qsTr("Velocity of its own")
            checked: root.velocitySet
            onToggled: PhysicsSetup.setValueJson(root.item.path + "/values/U", checked ? JSON.stringify([0, 0, 0]) : "")
        }
        VectorSettingRow {
            Layout.fillWidth: true
            visible: root.hasVelocity && root.velocitySet
            label: qsTr("U (m/s)")
            unit: "m/s"
            path: root.item.path && root.velocitySet ? root.item.path + "/values/U" : ""
            currentJson: JSON.stringify(value)
            value: root.velocitySet ? root.item.values["U"] : [0, 0, 0]
            onEdited: function(v) { PhysicsSetup.setValueJson(root.item.path + "/values/U", JSON.stringify(v)) }
        }
    }
}
