import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FluidDomain
import "."

// The numbers of one of your plugs (FluidDomain.userPlugs), in millimetres
ColumnLayout {
    id: root

    required property var plug
    readonly property bool box: plug.shape === "box"
    function set(changes) { FluidDomain.updateUserPlug(root.plug.index, changes) }

    spacing: 4
    RowLayout {
        Layout.fillWidth: true
        Label { text: qsTr("Shape"); color: Style.textColor; font.pixelSize: 11; Layout.fillWidth: true }
        UnitButtonRow {
            implicitWidth: 150
            units: [{ id: "cylinder", label: qsTr("Round") }, { id: "box", label: qsTr("Box") }]
            current: root.plug.shape
            onChosen: function(id) { root.set({ shape: id }) }
        }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        label: qsTr("Base (mm)")
        hint: qsTr("Where the plug starts, inside the opening")
        value: root.plug.base
        onEdited: function(value) { root.set({ base: value }) }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        label: qsTr("Axis, out")
        hint: qsTr("Its direction, out of the cavity")
        value: root.plug.axis
        onEdited: function(value) { root.set({ axis: value }) }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        visible: root.box
        label: qsTr("Width along")
        value: root.plug.xdir
        onEdited: function(value) { root.set({ xdir: value }) }
    }
    SettingRow {
        Layout.fillWidth: true
        visible: !root.box
        label: qsTr("Radius (mm)")
        value: root.plug.radius
        onEdited: function(number) { root.set({ radius: number }) }
    }
    SettingRow {
        Layout.fillWidth: true
        visible: root.box
        label: qsTr("Width (mm)")
        value: root.plug.width
        onEdited: function(number) { root.set({ width: number }) }
    }
    SettingRow {
        Layout.fillWidth: true
        visible: root.box
        label: qsTr("Height (mm)")
        value: root.plug.height
        onEdited: function(number) { root.set({ height: number }) }
    }
    SettingRow {
        Layout.fillWidth: true
        label: qsTr("Length (mm)")
        value: root.plug.length
        onEdited: function(number) { root.set({ length: number }) }
    }
    RowLayout {
        Layout.fillWidth: true
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Or drag its arrows in the view: light blue moves it, blue sets its length, yellow its size.")
            color: Style.mutedText
            font.pixelSize: 10
        }
        AppButton { text: qsTr("Delete"); implicitHeight: 24; onClicked: FluidDomain.removeUserPlug(root.plug.index) }
        AppButton { text: qsTr("Done"); implicitHeight: 24; onClicked: FluidDomain.selectedPlug = -1 }
    }
}
