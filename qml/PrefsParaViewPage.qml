import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import AppConfig
import "."

// Preferences' ParaView page: the program Open in ParaView starts
ColumnLayout {
    id: root

    required property var prefs
    Layout.fillWidth: true
    // A page with nothing shown takes no room
    visible: prefs.pageShown("paraview")
    spacing: 0

    PrefsSection {
        prefs: root.prefs
        page: "paraview"
        title: qsTr("Program")
        PrefsRow {
            label: qsTr("ParaView")
            help: qsTr("The program Postprocessing's Open in ParaView starts, with the case's case.foam.")
            PrefsPathField {
                path: ConfigManager.paraviewPath
                placeholder: qsTr("paraview, from PATH")
                onEdited: function(text) { ConfigManager.paraviewPath = text }
                onBrowse: paraviewFileDialog.open()
            }
        }
        PrefsNote {
            text: qsTr("Left empty, or where it is no longer a program, STORM starts paraview from PATH.")
        }
    }

    FileDialog {
        id: paraviewFileDialog
        title: qsTr("Select ParaView Executable")
        currentFolder: ConfigManager.paraviewPath
            ? Qt.resolvedUrl(ConfigManager.paraviewPath)
            : StandardPaths.standardLocations(StandardPaths.HomeLocation)[0]
        nameFilters: ["Executables (*)"]
        onAccepted: ConfigManager.paraviewPath = ConfigManager.localPath(selectedFile)
    }
}
