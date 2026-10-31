import QtQuick
import QtQuick.Controls
import "."

// A menu item that shows its key. The key itself is a Shortcut in TopMenuBar,
// which works while the menu is closed.
MenuItem {
    id: root

    property string hint: ""

    Text {
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        text: root.hint
        font.pixelSize: 11
        color: Style.textColor
        opacity: root.enabled ? 0.7 : 0.3
    }
}
