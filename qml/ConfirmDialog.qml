import QtQuick
import QtQuick.Controls
import "."

// Asks before something that cannot be undone
Dialog {
    id: root
    modal: true
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(420, parent.width - 40)
    height: 180

    property string message: ""
    property string confirmText: ""

    contentItem: Label {
        wrapMode: Text.Wrap
        color: Style.textColor
        text: root.message
    }

    footer: DialogButtonBox {
        Button { text: root.confirmText; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        Button { text: qsTr("Cancel"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
    }

    background: Rectangle {
        color: Style.backgroundColor
        border.color: Style.headerColor
        radius: 8
    }
}
