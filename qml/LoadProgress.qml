import QtQuick
import "."

// A card over the view while files are read for it: what is loading, the step under
// way, and how far, as a bar; a bar that sweeps where the system cannot tell how far
Rectangle {
    id: root

    required property var viewport
    readonly property real progress: viewport.loadProgress
    readonly property bool known: progress >= 0

    visible: viewport.loading
    implicitWidth: 300
    implicitHeight: 58
    radius: 8
    color: Style.viewTray
    border.color: Style.viewTrayBorder

    Text {
        id: title
        anchors.left: parent.left
        anchors.right: percent.left
        anchors.top: parent.top
        anchors.leftMargin: 14
        anchors.rightMargin: 8
        anchors.topMargin: 10
        text: root.viewport.loadTitle
        elide: Text.ElideMiddle
        color: Style.viewText
        font.pixelSize: 12
    }
    Text {
        id: percent
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.baseline: title.baseline
        visible: root.known
        text: Math.floor(root.progress * 100) + "%"
        color: Style.viewIcon
        font.pixelSize: 11
        font.family: "monospace"
    }
    Text {
        anchors.left: title.left
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.top: title.bottom
        anchors.topMargin: 2
        text: root.viewport.loadDetail
        elide: Text.ElideRight
        color: Style.viewIcon
        font.pixelSize: 10
    }

    Rectangle {
        id: track
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 14
        anchors.bottomMargin: 10
        height: 4
        radius: 2
        clip: true
        color: Style.viewTrayBorder

        Rectangle {
            id: fill
            height: parent.height
            radius: 2
            color: Style.viewActiveIcon
            width: root.known ? parent.width * root.progress : parent.width * 0.3
            Behavior on width { enabled: root.known; NumberAnimation { duration: 180 } }
            // Back and forth while how far is not known
            SequentialAnimation on x {
                running: root.visible && !root.known
                loops: Animation.Infinite
                NumberAnimation { from: -track.width * 0.3; to: track.width; duration: 1200; easing.type: Easing.InOutQuad }
            }
        }
    }
    onKnownChanged: if (known) fill.x = 0
}
