import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FluidDomain
import "."

// One region of the void: whether it is part of the fluid, its volume, and its ports
RowLayout {
    id: root

    required property var region

    spacing: 4
    AppCheckBox {
        checked: root.region.kept
        enabled: !FluidDomain.busy
        onToggled: FluidDomain.setRegionKept(root.region.id, checked)
    }
    Label {
        text: "#" + root.region.id
        color: Style.white
        font.pixelSize: 11
        font.bold: true
        Layout.preferredWidth: 30
    }
    Label {
        Layout.fillWidth: true
        text: qsTr("%1 mm³").arg(Number(root.region.volume).toLocaleString(Qt.locale(), "f", 1))
        color: root.region.kept ? Style.white : Style.textColor
        font.pixelSize: 11
    }
    Label {
        visible: root.region.ports.length > 0
        text: qsTr("ports %1").arg(root.region.ports.join(", "))
        color: Style.mutedText
        font.pixelSize: 10
    }
    FluidTag { visible: !root.region.valid; text: qsTr("invalid"); tint: Style.errorColor }
}
