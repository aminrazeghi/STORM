import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import Updates
import FileAssociation
import "."

// Preferences' General page: where new projects go, how .storm files open, and updates
ColumnLayout {
    id: root

    required property var prefs
    Layout.fillWidth: true
    // A page with nothing shown takes no room
    visible: prefs.pageShown("general")
    spacing: 0

    PrefsSection {
        prefs: root.prefs
        page: "general"
        title: qsTr("Projects")
        PrefsRow {
            label: qsTr("New projects go in")
            help: qsTr("New projects and examples are made in a folder of their own here. Empty goes back to %1.").arg(ConfigManager.defaultProjectsDirectory)
            ProjectsFolderField { Layout.fillWidth: true }
        }
    }

    PrefsSection {
        prefs: root.prefs
        page: "general"
        title: qsTr("Project files")
        chip: FileAssociation.registered ? qsTr("opens with STORM") : ""
        PrefsNote {
            color: Style.textColor
            font.pixelSize: 12
            text: !FileAssociation.supported
                  ? qsTr("Projects are saved as .storm files. This system's file types cannot be set from STORM.")
                  : FileAssociation.registered
                    ? qsTr("Projects are saved as .storm files, which open with this STORM when double-clicked: %1").arg(FileAssociation.launcher)
                    : qsTr("Projects are saved as .storm files. Let the system open them with this STORM when they are double-clicked (for you only; no administrator rights needed).")
        }
        AppButton {
            leftPadding: 16
            rightPadding: 16
            implicitHeight: 32
            visible: FileAssociation.supported
            text: FileAssociation.registered ? qsTr("Register Again") : qsTr("Open .storm Files with STORM")
            onClicked: FileAssociation.registerFileType()
        }
    }

    PrefsSection {
        prefs: root.prefs
        page: "general"
        title: qsTr("Updates")
        chip: Updates.available ? qsTr("%1 available").arg(Updates.latestVersion) : ""
        AppCheckBox {
            text: qsTr("Check for updates when STORM starts")
            font.pixelSize: 12
            checked: ConfigManager.checkForUpdates
            onToggled: ConfigManager.checkForUpdates = checked
        }
        PrefsNote {
            text: qsTr("Asks GitHub (%1) for the latest release, without any details of you or your projects; a newer one shows as Update in the title bar.").arg(Updates.repository)
        }
        RowLayout {
            spacing: 10
            AppButton {
                implicitWidth: 120
                text: qsTr("Check Now")
                onClicked: Updates.check(true)
            }
            Label {
                Layout.fillWidth: true
                text: Updates.message !== "" ? Updates.message : qsTr("This is STORM %1.").arg(Updates.currentVersion)
                color: Style.mutedText
                font.pixelSize: 11
                elide: Text.ElideRight
            }
        }
    }
}
