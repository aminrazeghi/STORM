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
        background: Rectangle { color: Style.consoleBackground; border.color: Style.panelColor; radius: 3 }
        onEditingFinished: {
            ConfigManager.projectsDirectory = text
            text = ConfigManager.projectsDirectory
        }
    }
    Button {
        text: qsTr("Browse…")
        contentItem: Text {
            text: parent.text; font: parent.font; color: Style.textColor
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle { color: parent.down ? Style.highlightColor : Style.panelColor; radius: 4 }
        onClicked: folderDialog.open()
    }
    FolderDialog {
        id: folderDialog
        title: qsTr("Choose where new projects go")
        onAccepted: ConfigManager.projectsDirectory = ConfigManager.localPath(selectedFolder)
    }
}
