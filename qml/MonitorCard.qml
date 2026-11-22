import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Monitors
import PhysicsSetup
import "."

// One monitor in the Run tab's Monitors: its kind, what it records, its settings, and
// what is wrong with them or why it is not written. Removing it deletes its settings.
ColumnLayout {
    id: root

    property string name: ""
    // The region view's addon it is an instance of, and the instance, null when dormant
    property var addon: ({})
    property var instance: null
    property bool expanded: false
    signal toggled()

    readonly property var info: { Monitors.revision; return Monitors.monitor(root.name) }
    readonly property var values: {
        const all = {}
        for (const param of (instance ? instance.params : []))
            all[param.key] = param.value
        return all
    }
    readonly property bool problem: info.state === "invalid" || info.state === "unavailable"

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
            MonitorStateDot { state: root.info.state || ""; message: root.info.message || "" }
            Text {
                text: root.name
                color: Style.white
                font.pixelSize: 12
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                text: root.addon.label || ""
                color: Style.mutedText
                font.pixelSize: 10
                elide: Text.ElideRight
            }
            ToolButton {
                implicitWidth: 22
                implicitHeight: 22
                z: 1
                ToolTip.text: qsTr("Remove this monitor")
                ToolTip.visible: hovered
                ToolTip.delay: 400
                onClicked: PhysicsSetup.removeItem(root.addon.collection, root.name)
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
            onClicked: root.toggled()
        }
    }
    // Its problem shows even when it is folded
    Label {
        Layout.fillWidth: true
        Layout.leftMargin: 6
        visible: root.problem
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: root.info.state === "invalid" ? Style.errorColor : Style.warningColor
        text: root.info.message || ""
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 6
        visible: root.expanded
        spacing: 4
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: (root.addon.monitor || {}).about || ""
        }
        Repeater {
            model: root.instance ? root.instance.params : []
            ParameterField {
                required property var modelData
                Layout.fillWidth: true
                spec: modelData
                siblings: root.values
                showAdvanced: true
            }
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 10
            color: Style.mutedText
            text: qsTr("OpenFOAM writes it to postProcessing/%1/.").arg(root.name)
        }
    }
}
