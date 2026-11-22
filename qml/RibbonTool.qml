import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import "."

ToolButton {
    id: root

    required property string label
    required property url iconSource
    property bool active: false
    // A short description, shown on hovering
    property string hint: ""
    // A number in the icon's corner: a section's place in its sequence, or jobs to come
    property string badge: ""
    // The tab's main action, filled; busy, it shows what is under way and a spinner
    property bool primary: false
    property bool busy: false

    // Wider for a long label, which would otherwise run into the next tool; the main
    // action keeps one width, so its label can change while it works
    implicitWidth: primary ? 132 : Math.max(70, labelText.implicitWidth + 12)
    implicitHeight: 50
    padding: 0
    opacity: enabled || busy ? 1 : 0.4
    ToolTip.text: hint
    ToolTip.visible: hovered && hint !== ""
    ToolTip.delay: 600
    contentItem: Column {
        spacing: 4
        topPadding: 6
        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 22
            height: 22
            IconImage {
                anchors.fill: parent
                visible: !root.busy
                sourceSize: Qt.size(22, 22)
                source: root.iconSource
                color: root.primary ? Style.accentText : root.active ? Style.accentText : Style.highlightColor
            }
            BusyIndicator {
                anchors.fill: parent
                visible: root.busy
                running: root.busy
                padding: 0
            }
            Rectangle {
                visible: root.badge !== ""
                x: -width - 3
                y: 4
                width: Math.max(13, badgeText.implicitWidth + 6)
                height: 13
                radius: 6.5
                color: root.active ? Style.highlightColor : Style.accentBackground
                border.color: Style.highlightColor
                Text {
                    id: badgeText
                    anchors.centerIn: parent
                    text: root.badge
                    color: root.active ? "#ffffff" : Style.accentText
                    font.pixelSize: 8
                    font.bold: true
                }
            }
        }
        Text {
            id: labelText
            anchors.horizontalCenter: parent.horizontalCenter
            width: root.primary ? root.width - 8 : implicitWidth
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: root.label
            color: root.primary ? Style.accentText : Style.white
            font.pixelSize: 10
            font.bold: root.primary
        }
    }
    background: Rectangle {
        radius: 4
        color: root.hovered ? Style.hoverColor : root.active || root.primary ? Style.accentBackground : "transparent"
        border.color: root.primary ? Style.highlightColor : "transparent"
    }
}
