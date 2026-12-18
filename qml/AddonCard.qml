import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// One instance of an addon of the region, such as a heat source: its name and its settings.
// Removing it deletes them.
ColumnLayout {
    id: root

    // The region view's addon, and its instance {item, path, params}
    property var addon: ({})
    property var instance: ({})
    property bool expanded: true

    readonly property var values: {
        const all = {}
        for (const param of (instance.params || []))
            all[param.key] = param.value
        return all
    }

    spacing: 4

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: header.implicitHeight + 8
        radius: 4
        color: headerMouse.containsMouse ? Style.hoverColor : Style.panelAltColor
        RowLayout {
            id: header
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 2
            spacing: 6
            Text { text: root.expanded ? "▾" : "▸"; color: Style.mutedText; font.pixelSize: 11 }
            Text {
                Layout.fillWidth: true
                text: root.instance.item || ""
                color: Style.white
                font.pixelSize: 12
                font.bold: true
                elide: Text.ElideRight
            }
            ToolButton {
                implicitWidth: 22
                implicitHeight: 22
                z: 1
                ToolTip.text: qsTr("Remove %1").arg(root.instance.item || "")
                ToolTip.visible: hovered
                ToolTip.delay: 400
                onClicked: PhysicsSetup.removeItem(root.addon.collection, root.instance.item)
                contentItem: Text { text: "✕"; font.pixelSize: 11; color: Style.errorColor; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
            }
        }
        MouseArea {
            id: headerMouse
            anchors.fill: parent
            anchors.rightMargin: 26
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.expanded = !root.expanded
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 6
        visible: root.expanded
        spacing: 4
        Repeater {
            model: root.instance.params || []
            ParameterField {
                required property var modelData
                Layout.fillWidth: true
                spec: modelData
                siblings: root.values
                showAdvanced: true
            }
        }
    }
}
