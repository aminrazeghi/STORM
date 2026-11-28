import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FluidDomain
import "."

// One body of the part: whether it bounds the fluid
RowLayout {
    id: root

    required property var body

    spacing: 4
    AppCheckBox {
        checked: root.body.included
        enabled: root.body.closed && !FluidDomain.busy
        onToggled: FluidDomain.setBodyIncluded(root.body.index, checked)
    }
    Label {
        Layout.fillWidth: true
        text: root.body.name
        color: root.body.included ? Style.white : Style.mutedText
        font.pixelSize: 11
        elide: Text.ElideRight
    }
    FluidTag { visible: !root.body.closed; text: qsTr("open"); tint: Style.errorColor }
    Label {
        text: qsTr("%1 mm³").arg(Number(root.body.volume).toLocaleString(Qt.locale(), "f", 0))
        color: Style.mutedText
        font.pixelSize: 10
    }
}
