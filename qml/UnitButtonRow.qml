import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Joined buttons, one per unit ({id, label}, shown by its label or else its id), the chosen
// one shaded; each an equal share of the row, a label too long for it elided and whole in
// its tooltip
Rectangle {
    id: root

    property var units: []
    property string current: ""
    signal chosen(string id)

    implicitHeight: 30
    radius: 4
    color: Style.fieldColor
    border.color: Style.handleColor
    clip: true

    RowLayout {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0
        Repeater {
            model: root.units
            Rectangle {
                id: cell
                required property var modelData
                required property int index
                Layout.fillWidth: true
                Layout.fillHeight: true
                // Equal shares, whatever each label's length
                Layout.preferredWidth: 1
                color: cell.modelData.id === root.current ? Style.accentBackground : hover.hovered ? Style.hoverColor : "transparent"
                Rectangle { visible: cell.index > 0; width: 1; height: parent.height; color: Style.handleColor }
                Text {
                    id: label
                    anchors.fill: parent
                    anchors.leftMargin: 3
                    anchors.rightMargin: 3
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    text: cell.modelData.label || cell.modelData.id
                    color: cell.modelData.id === root.current ? Style.white : Style.textColor
                    font.pixelSize: 12
                    font.bold: cell.modelData.id === root.current
                }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                ToolTip.visible: hover.hovered && label.truncated
                ToolTip.text: label.text
                ToolTip.delay: 500
                TapHandler { onTapped: root.chosen(cell.modelData.id) }
            }
        }
    }
}
