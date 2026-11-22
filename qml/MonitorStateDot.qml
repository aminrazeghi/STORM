import QtQuick
import QtQuick.Controls
import "."

// A monitor's state as a dot, with its message as a tooltip: recording (blue), recorded
// (green), waiting or not run yet (grey), failed or invalid (red), not available (amber)
Rectangle {
    id: root

    property string state: ""
    property string message: ""

    implicitWidth: 8
    implicitHeight: 8
    radius: 4
    color: ({ running: Style.highlightColor, recorded: Style.successColor, failed: Style.errorColor,
              invalid: Style.errorColor, unavailable: Style.warningColor })[state] || Style.mutedText

    HoverHandler { id: hover }
    ToolTip.text: root.message
    ToolTip.visible: hover.hovered && root.message !== ""
    ToolTip.delay: 300
}
