import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import "."

// The open project's own settings: for now, how its files are written. Edits apply at
// once; the solver's files follow on the next save, and a mesh on its next generation.
Dialog {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(520, Overlay.overlay ? Overlay.overlay.width - 40 : 520)
    padding: 0

    onOpened: form.refresh()

    background: Rectangle { color: Style.backgroundColor; border.color: Style.handleColor; radius: 6 }

    header: ColumnLayout {
        spacing: 0
        Label {
            Layout.fillWidth: true
            Layout.margins: 14
            Layout.bottomMargin: 10
            text: qsTr("Project Settings: %1").arg(ProjectManager.projectName)
            color: Style.white
            font.pixelSize: 14
            font.bold: true
            elide: Text.ElideRight
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }
    }

    contentItem: ColumnLayout {
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 18
            Layout.bottomMargin: 0
            spacing: 6
            SectionTitle { title: qsTr("Writing files") }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: Style.mutedText
                text: qsTr("controlDict's entries for how meshes, fields, and time directories are written. A mesh already made keeps its format until it is generated again. Hover over a setting for what it does.")
            }
            WriteSettingsForm {
                id: form
                Layout.fillWidth: true
                Layout.topMargin: 4
            }
        }

        AppButton {
            Layout.alignment: Qt.AlignRight
            Layout.margins: 14
            Layout.topMargin: 18
            text: qsTr("Close")
            implicitWidth: 80
            onClicked: root.close()
        }
    }
}
