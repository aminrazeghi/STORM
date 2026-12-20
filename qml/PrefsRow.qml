import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A setting in a Preferences section: its name on the left, with ⓘ for `help`, and its
// controls to the right
RowLayout {
    id: root

    property string label
    property string help
    default property alias content: controls.data

    Layout.fillWidth: true
    spacing: 12

    RowLayout {
        Layout.preferredWidth: 190
        Layout.minimumWidth: 190
        Layout.maximumWidth: 190
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: 6
        spacing: 6
        Text {
            Layout.maximumWidth: 170
            text: root.label
            color: Style.white
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        Text {
            visible: root.help !== ""
            text: "ⓘ"
            color: Style.mutedText
            font.pixelSize: 13
            HoverHandler { id: helpHover }
            ToolTip.visible: helpHover.hovered
            ToolTip.text: root.help
            ToolTip.delay: 300
        }
        Item { Layout.fillWidth: true }
    }
    RowLayout {
        id: controls
        Layout.fillWidth: true
        spacing: 6
    }
}
