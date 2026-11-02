import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import AppConfig
import "."

// Where new projects go. Clearing it goes back to the default.
RowLayout {
    id: root
    spacing: 6

    TextField {
        id: field
        Layout.fillWidth: true
        text: ConfigManager.projectsDirectory
        color: Style.white
        font.pixelSize: 11
        background: Rectangle { radius: 4; color: Style.fieldColor; border.color: field.activeFocus ? Style.highlightColor : Style.handleColor }
        onEditingFinished: {
            ConfigManager.projectsDirectory = text
            text = ConfigManager.projectsDirectory
        }
    }
    AppButton {
        implicitWidth: 80
        text: qsTr("Browse…")
        onClicked: folderDialog.open()
    }
    FolderDialog {
        id: folderDialog
        title: qsTr("Choose where new projects go")
        onAccepted: ConfigManager.projectsDirectory = ConfigManager.localPath(selectedFolder)
    }
}
