import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import QtQuick.Layouts
import "."

// A row of the view's right-click menu: an icon, the label, and its key or a submenu's arrow.
// The key itself is a Shortcut elsewhere, which works while the menu is closed.
MenuItem {
    id: root

    property string iconSource: ""
    property string hint: ""

    implicitWidth: 264
    implicitHeight: 34
    leftPadding: 10
    rightPadding: 10
    arrow: null
    indicator: null

    background: Rectangle {
        radius: 6
        color: root.highlighted && root.enabled ? Style.viewHover : "transparent"
    }

    contentItem: RowLayout {
        spacing: 11
        opacity: root.enabled ? 1 : 0.4
        Item {
            implicitWidth: 18
            implicitHeight: 18
            IconImage {
                anchors.fill: parent
                // A submenu's icon is its Menu's
                readonly property url shown: root.iconSource !== "" ? root.iconSource : root.icon.source
                visible: String(shown) !== ""
                sourceSize: Qt.size(18, 18)
                source: shown
                color: root.checked ? Style.viewActiveIcon : Style.viewIcon
            }
        }
        Text {
            Layout.fillWidth: true
            text: root.text
            elide: Text.ElideRight
            font.pixelSize: 13
            color: root.checked ? Style.viewActiveIcon : Style.viewText
        }
        Text {
            visible: root.hint !== ""
            text: root.hint
            font.family: "monospace"
            font.pixelSize: 11
            color: Style.viewIcon
        }
        Text {
            visible: root.checked || root.subMenu !== null
            text: root.subMenu ? "›" : "✓"
            font.pixelSize: root.subMenu ? 16 : 12
            color: root.checked ? Style.viewActiveIcon : Style.viewIcon
        }
    }
}
