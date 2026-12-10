import QtQuick
import QtQuick.Controls
import Updates
import "."

// In the title bar while a newer STORM is released (Updates): its version, and a click
// opens the release's page on GitHub
Rectangle {
    id: root

    visible: Updates.available
    implicitWidth: label.implicitWidth + 16
    implicitHeight: 20
    radius: 10
    color: hover.hovered ? Qt.lighter(Style.highlightColor, 1.15) : Style.highlightColor

    Text {
        id: label
        anchors.centerIn: parent
        text: qsTr("↑ Update %1").arg(Updates.latestVersion)
        color: "white"
        font.pixelSize: 11
        font.bold: true
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: Qt.openUrlExternally(Updates.releaseUrl) }
    ToolTip.visible: hover.hovered
    ToolTip.delay: 400
    ToolTip.text: qsTr("STORM %1 is available; this is %2. Click to open its release page on GitHub (%3).")
                  .arg(Updates.latestVersion).arg(Updates.currentVersion).arg(Updates.repository)
}
