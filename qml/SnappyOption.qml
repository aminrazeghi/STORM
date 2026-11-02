import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A checkbox in a panel, with what it does as a tooltip
AppCheckBox {
    id: root

    property string hint: ""

    Layout.fillWidth: true
    ToolTip.text: hint
    ToolTip.visible: hovered && hint !== ""
    ToolTip.delay: 500
}
