import QtQuick
import QtQuick.Controls
import "."

// A row of ParameterMenu: a mark on the one in use, its name, and its value at the right
MenuItem {
    id: root

    property bool marked: false
    property bool dimmed: false
    property string value: ""
    property string tip: ""

    implicitHeight: 24
    leftPadding: 6
    rightPadding: 8
    topPadding: 0
    bottomPadding: 0
    indicator: null
    arrow: null
    ToolTip.text: tip
    ToolTip.visible: hovered && tip !== ""
    ToolTip.delay: 500

    background: Rectangle {
        radius: 4
        color: root.highlighted && root.enabled ? Style.accentBackground : "transparent"
    }
    contentItem: Item {
        opacity: root.enabled ? (root.dimmed ? 0.6 : 1) : 0.5
        Text {
            id: mark
            width: 16
            anchors.verticalCenter: parent.verticalCenter
            text: root.marked ? "✓" : ""
            color: Style.lightBlue
            font.pixelSize: 11
        }
        Text {
            anchors.left: mark.right
            anchors.right: shown.left
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            color: root.marked ? Style.lightBlue : Style.white
            font.pixelSize: 11
            elide: Text.ElideRight
        }
        Text {
            id: shown
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, parent.width * 0.5)
            text: root.value
            color: Style.textColor
            font.pixelSize: 10
            font.family: "monospace"
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignRight
        }
    }
}
