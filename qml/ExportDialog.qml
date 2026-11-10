import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import AppConfig
import History
import "."

// File → Export for HPC: the case, the final STLs, and Allrun with the commands Ryujin ran
Dialog {
    id: root
    modal: true
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(720, parent.width - 40)
    height: Math.min(620, parent.height - 40)
    title: qsTr("Export for HPC")

    property string folder: ""
    property bool includeMesh: false
    // One .zip file instead of a folder; set before opening
    property bool zip: false
    function openWith(zipped) {
        zip = zipped
        open()
    }
    property var summary: ({})
    property string script: ""

    function refresh() {
        summary = History.exportSummary(includeMesh)
        script = History.exportScript(includeMesh)
    }
    onOpened: {
        includeMesh = History.exportSummary(false).includeMeshSuggested === true
        if (folder === "")
            folder = ConfigManager.projectsDirectory
        refresh()
    }
    onIncludeMeshChanged: if (visible) refresh()

    contentItem: ColumnLayout {
        spacing: 8

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 11
            text: qsTr("Writes %1-hpc (or %1-hpc.zip) into the folder: the case, the project's STLs as they are now, and Allrun, the OpenFOAM commands Ryujin ran, to run with standard OpenFOAM, such as on a cluster. Geometry edits are not in Allrun: their result, the final STLs, is exported.")
                  .arg(ProjectManager.projectName)
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            TextField {
                id: folderField
                Layout.fillWidth: true
                text: root.folder
                color: Style.white
                font.pixelSize: 11
                background: Rectangle { radius: 4; color: Style.fieldColor; border.color: folderField.activeFocus ? Style.highlightColor : Style.handleColor }
                onEditingFinished: root.folder = text
            }
            AppButton {
                implicitWidth: 80
                text: qsTr("Browse…")
                onClicked: folderDialog.open()
            }
        }
        AppCheckBox {
            text: qsTr("Include the mesh files")
            checked: root.includeMesh
            enabled: root.summary.hasMesh === true
            onToggled: root.includeMesh = checked
        }
        AppCheckBox {
            text: qsTr("Zip it: %1-hpc.zip, with Allrun still executable once unzipped").arg(ProjectManager.projectName)
            checked: root.zip
            onToggled: root.zip = checked
        }
        Repeater {
            model: root.summary.notes || []
            Label {
                required property string modelData
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: Style.warningColor
                text: modelData
            }
        }
        Label {
            color: Style.textColor
            font.pixelSize: 11
            font.bold: true
            text: qsTr("Allrun")
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            TextArea {
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.NoWrap
                font.family: "monospace"
                font.pixelSize: 11
                color: Style.white
                text: root.script
                background: Rectangle { radius: 4; color: Style.fieldColor }
            }
        }
    }

    footer: DialogButtonBox {
        Button {
            text: qsTr("Export")
            enabled: root.folder !== ""
            DialogButtonBox.buttonRole: DialogButtonBox.ApplyRole
            onClicked: History.exportProject(root.folder, root.includeMesh, root.zip)
        }
        Button { text: qsTr("Cancel"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
    }

    background: Rectangle {
        color: Style.backgroundColor
        border.color: Style.headerColor
        radius: 8
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Choose where to export the project")
        onAccepted: root.folder = ConfigManager.localPath(selectedFolder)
    }
}
