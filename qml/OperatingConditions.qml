import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// Where the pressure's level is fixed when no patch fixes it, such as a closed domain
ColumnLayout {
    id: root

    property var operating: ({})
    readonly property bool byPoint: operating.pRefPoint !== undefined && operating.pRefPoint !== null

    spacing: 6

    SectionTitle { title: qsTr("Reference pressure") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: root.operating.needsReference
              ? qsTr("No patch fixes the pressure, so its level is set at one place.")
              : qsTr("A patch fixes the pressure, so these are not written. They apply if none does.")
    }
    AppCheckBox {
        text: qsTr("At a point, rather than a cell")
        checked: root.byPoint
        onToggled: PhysicsSetup.setValueJson(root.operating.path + "/pRefPoint", JSON.stringify(checked ? [0, 0, 0] : undefined) || "")
    }
    SettingRow {
        Layout.fillWidth: true
        visible: !root.byPoint
        label: qsTr("Cell")
        integer: true
        minimum: 0
        value: root.operating.pRefCell || 0
        path: root.operating.path ? root.operating.path + "/pRefCell" : ""
        onEdited: function(number) { PhysicsSetup.setValueJson(root.operating.path + "/pRefCell", JSON.stringify(number) || "") }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        visible: root.byPoint
        label: qsTr("Point (m)")
        value: root.byPoint ? root.operating.pRefPoint : [0, 0, 0]
        path: root.byPoint ? root.operating.path + "/pRefPoint" : ""
        currentJson: JSON.stringify(value)
        unit: "m"
        onEdited: function(point) { PhysicsSetup.setValueJson(root.operating.path + "/pRefPoint", JSON.stringify(point) || "") }
    }
    SettingRow {
        Layout.fillWidth: true
        label: qsTr("Value there")
        hint: qsTr("Kinematic (m²/s²) for incompressible solvers")
        value: root.operating.pRefValue || 0
        path: root.operating.path ? root.operating.path + "/pRefValue" : ""
        onEdited: function(number) { PhysicsSetup.setValueJson(root.operating.path + "/pRefValue", JSON.stringify(number) || "") }
    }
}
