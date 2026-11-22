import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// One kind of monitor in MonitorTypeMenu: its name, what it records, and why it cannot
// be added where it cannot
Rectangle {
    id: root

    // {label, about, enabled, note, residuals}
    property var kind: ({})
    signal chosen()

    implicitHeight: column.implicitHeight + 10
    radius: 4
    color: mouse.containsMouse && root.kind.enabled ? Style.hoverColor : "transparent"

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: 1
        Text {
            text: root.kind.label || ""
            color: root.kind.enabled ? Style.white : Style.mutedText
            font.pixelSize: 12
        }
        Text {
            Layout.fillWidth: true
            visible: (root.kind.about || "") !== ""
            text: root.kind.about || ""
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            color: Style.mutedText
            font.pixelSize: 10
        }
        Text {
            Layout.fillWidth: true
            visible: (root.kind.note || "") !== ""
            text: root.kind.note || ""
            wrapMode: Text.Wrap
            color: root.kind.residuals ? Style.textColor : Style.warningColor
            font.pixelSize: 10
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: root.kind.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: if (root.kind.enabled) root.chosen()
    }
}
