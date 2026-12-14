import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import FoamJobRunner
import Updates
import "."

// Opened from the title bar's Update badge: the release found, and installing it: run as the
// AppImage, only what changed is downloaded and STORM restarts into it; installed on Windows,
// the release's installer is downloaded and checked, and restarting runs it, which starts STORM
// again. Otherwise why it cannot be installed here, and its release page
Popup {
    id: root

    width: 360
    padding: 14
    modal: false
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    readonly property string installState: Updates.installState
    readonly property bool working: installState === "preparing" || installState === "updating"

    background: Rectangle {
        color: Style.backgroundColor
        border.color: Style.handleColor
        radius: 8
    }

    contentItem: ColumnLayout {
        spacing: 10

        Label {
            Layout.fillWidth: true
            text: root.installState === "installed" ? qsTr("STORM %1 is ready").arg(Updates.latestVersion)
                                                    : qsTr("STORM %1 is available").arg(Updates.latestVersion)
            color: Style.white
            font.pixelSize: 14
            font.bold: true
            elide: Text.ElideRight
        }
        Label {
            Layout.fillWidth: true
            visible: root.installState !== "installed"
            text: !Updates.canInstall ? qsTr("This is %1. %2").arg(Updates.currentVersion).arg(Updates.installUnavailableReason)
                  : Updates.updateMethod === "installer"
                  ? qsTr("This is %1. Updating downloads the new version's installer and checks it; restarting then installs it over this version and starts STORM again.")
                        .arg(Updates.currentVersion)
                  : qsTr("This is %1. Updating downloads only what changed, often a tenth of the AppImage, and puts the new version in the same folder.")
                        .arg(Updates.currentVersion)
            color: Style.textColor
            wrapMode: Text.Wrap
        }

        // Under way
        ColumnLayout {
            Layout.fillWidth: true
            visible: root.working
            spacing: 4
            Label {
                Layout.fillWidth: true
                text: Updates.installStage + (Updates.installProgress >= 0 ? qsTr("… %1%").arg(Math.round(Updates.installProgress * 100)) : "…")
                color: Style.textColor
                elide: Text.ElideRight
            }
            ProgressBar {
                Layout.fillWidth: true
                from: 0
                to: 1
                value: Math.max(0, Updates.installProgress)
                indeterminate: Updates.installProgress < 0
            }
        }

        // What happened
        Label {
            Layout.fillWidth: true
            visible: (root.installState === "failed" || root.installState === "installed") && Updates.installMessage.length > 0
            text: Updates.installMessage
            color: root.installState === "failed" ? Style.errorColor : Style.textColor
            wrapMode: Text.WrapAnywhere
        }
        Label {
            Layout.fillWidth: true
            visible: root.installState === "installed" && FoamJobRunner.running
            text: qsTr("A job is running: restarting would end it. Restart once it is done, or stop it first.")
            color: Style.warningColor
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Item { Layout.fillWidth: true }
            AppButton {
                text: qsTr("Release Notes")
                visible: root.installState !== "installed"
                onClicked: Qt.openUrlExternally(Updates.releaseUrl)
            }
            AppButton {
                text: qsTr("Cancel")
                visible: root.working
                onClicked: Updates.cancelInstall()
            }
            AppButton {
                text: qsTr("Later")
                visible: root.installState === "installed"
                onClicked: root.close()
            }
            AppButton {
                primary: true
                visible: Updates.canInstall && (root.installState === "idle" || root.installState === "failed")
                text: root.installState === "failed" ? qsTr("Try Again") : qsTr("Update Now")
                onClicked: Updates.install()
            }
            AppButton {
                primary: true
                visible: root.installState === "installed"
                enabled: !FoamJobRunner.running
                text: Updates.updateMethod === "installer" ? qsTr("Restart and Install") : qsTr("Restart Now")
                onClicked: {
                    // The new version opens the project again, as saved
                    if (ProjectManager.hasProject && ProjectManager.isModified)
                        ProjectManager.saveProject()
                    Updates.restart(ProjectManager.hasProject ? ProjectManager.filePath : "")
                }
            }
        }
    }
}
