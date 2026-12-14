import QtQuick
import QtQuick.Controls
import Updates
import "."

// In the title bar while a newer STORM is released (Updates): its version, the update's
// progress once started, then a reminder to restart; a click opens UpdatePopup, which
// installs it (the AppImage, or Windows' installer) or links to its release page
Rectangle {
    id: root

    visible: Updates.available
    implicitWidth: label.implicitWidth + 16
    implicitHeight: 20
    radius: 10
    color: hover.hovered ? Qt.lighter(Style.highlightColor, 1.15) : Style.highlightColor

    readonly property string installState: Updates.installState

    Text {
        id: label
        anchors.centerIn: parent
        text: root.installState === "installed" ? qsTr("↻ Restart for %1").arg(Updates.latestVersion)
            : (root.installState === "preparing" || root.installState === "updating")
              ? (Updates.updateMethod === "installer"
                 ? (Updates.installProgress >= 0 ? qsTr("↓ Downloading %1%").arg(Math.round(Updates.installProgress * 100)) : qsTr("↓ Downloading…"))
                 : (Updates.installProgress >= 0 ? qsTr("↓ Updating %1%").arg(Math.round(Updates.installProgress * 100)) : qsTr("↓ Updating…")))
            : qsTr("↑ Update %1").arg(Updates.latestVersion)
        color: "white"
        font.pixelSize: 11
        font.bold: true
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: popup.opened ? popup.close() : popup.open() }
    ToolTip.visible: hover.hovered && !popup.opened
    ToolTip.delay: 400
    ToolTip.text: Updates.canInstall ? qsTr("STORM %1 is available; this is %2. Click to update.").arg(Updates.latestVersion).arg(Updates.currentVersion)
                                     : qsTr("STORM %1 is available; this is %2. Click for its release page on GitHub (%3).")
                                       .arg(Updates.latestVersion).arg(Updates.currentVersion).arg(Updates.repository)

    UpdatePopup {
        id: popup
        y: root.height + 6
        // Right-aligned with the badge, which sits near the window's right edge
        x: root.width - width
    }
}
