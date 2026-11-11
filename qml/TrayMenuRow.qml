import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import QtQuick.Layouts
import "."

// A choice in a menu of the tray: picked out in blue with a check when on
Rectangle {
    id: root

    property string iconSource: ""
    property string text: ""
    property bool checked: false
    signal clicked()

    Layout.fillWidth: true
    implicitWidth: 190
    implicitHeight: 32
    radius: 7
    color: checked ? Style.viewActive : hover.hovered ? Style.viewHover : "transparent"

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.clicked() }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: 8
        IconImage {
            sourceSize: Qt.size(18, 18)
            source: root.iconSource
            color: root.checked ? Style.viewActiveIcon : Style.viewIcon
        }
        Text {
            Layout.fillWidth: true
            text: root.text
            font.pixelSize: 12
            font.bold: root.checked
            color: root.checked ? Style.viewActiveIcon : Style.viewText
        }
        Text {
            visible: root.checked
            text: "✓"
            font.pixelSize: 13
            color: Style.viewActiveIcon
        }
    }
}
