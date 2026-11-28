import QtQuick
import QtQuick.Layouts
import "."

// Joined buttons, one per unit ({id, label}, shown by its label or else its id), the chosen
// one shaded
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
                color: cell.modelData.id === root.current ? Style.accentBackground : hover.hovered ? Style.hoverColor : "transparent"
                Rectangle { visible: cell.index > 0; width: 1; height: parent.height; color: Style.handleColor }
                Text {
                    anchors.centerIn: parent
                    text: cell.modelData.label || cell.modelData.id
                    color: cell.modelData.id === root.current ? Style.white : Style.textColor
                    font.pixelSize: 12
                    font.bold: cell.modelData.id === root.current
                }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.chosen(cell.modelData.id) }
            }
        }
    }
}
