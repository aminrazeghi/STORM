import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A checkbox in the Snappy panel, with what it does as a tooltip
CheckBox {
    id: root

    property string hint: ""

    Layout.fillWidth: true
    Layout.leftMargin: 4
    implicitHeight: 26
    font.pixelSize: 11
    ToolTip.text: hint
    ToolTip.visible: hovered && hint !== ""
    ToolTip.delay: 500
    contentItem: Text {
        text: root.text
        font: root.font
        color: Style.textColor
        leftPadding: root.indicator.width + 4
        verticalAlignment: Text.AlignVCenter
    }
}
