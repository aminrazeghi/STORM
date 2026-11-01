import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import AppConfig
import "."

// Laid over the main layout: starts a project, or reopens a previous one
Rectangle {
    id: root
    color: Style.backgroundColor

    property var projects: []

    function refresh() {
        projects = ConfigManager.previousProjects()
    }
    function show() {
        visible = true
        refresh()
        nameField.text = ""
        nameField.forceActiveFocus()
    }
    function create() {
        const name = nameField.text.trim()
        if (name === "")
            return
        if (!ConfigManager.ensureProjectsDirectory()) {
            errorLabel.text = qsTr("Cannot create the folder %1").arg(ConfigManager.projectsDirectory)
            return
        }
        errorLabel.text = ""
        ProjectManager.newProject(ConfigManager.projectsDirectory, name, "simpleFoam")
    }

    Component.onCompleted: show()
    Connections {
        target: ConfigManager
        function onProjectsDirectoryChanged() { root.refresh() }
    }

    // Nothing reaches the layout underneath
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: function(wheel) { wheel.accepted = true }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 32
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            Label { text: "Ryujin"; font.pixelSize: 28; font.bold: true; color: Style.white; Layout.fillWidth: true }
            Button {
                visible: ProjectManager.hasProject
                text: qsTr("Back to %1").arg(ProjectManager.projectName)
                onClicked: root.visible = false
            }
        }

        Label { text: qsTr("New project"); font.pixelSize: 14; font.bold: true; color: Style.textColor }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            TextField {
                id: nameField
                Layout.fillWidth: true
                Layout.maximumWidth: 420
                color: Style.white
                placeholderText: qsTr("Project name, e.g. cavity_flow")
                background: Rectangle { color: Style.consoleBackground; border.color: Style.panelColor; radius: 3 }
                onAccepted: root.create()
            }
            Button {
                text: qsTr("Create")
                enabled: nameField.text.trim() !== ""
                onClicked: root.create()
            }
            Button {
                text: qsTr("Open Other…")
                onClicked: openDialog.open()
            }
            Item { Layout.fillWidth: true }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Label {
                text: qsTr("In %1").arg(ConfigManager.projectsDirectory)
                color: Style.textColor
                font.pixelSize: 11
                elide: Text.ElideMiddle
                Layout.maximumWidth: 600
            }
            ToolButton {
                icon.source: "../icons/gear.png"
                icon.color: Style.white
                icon.width: 16
                icon.height: 16
                implicitWidth: 28
                implicitHeight: 28
                ToolTip.text: qsTr("Change where new projects go")
                ToolTip.visible: hovered
                ToolTip.delay: 400
                onClicked: folderPopup.open()
            }
            Item { Layout.fillWidth: true }
        }
        Label {
            id: errorLabel
            visible: text !== ""
            color: "#e06c75"
            font.pixelSize: 11
        }

        Label { text: qsTr("Previous projects"); font.pixelSize: 14; font.bold: true; color: Style.textColor; Layout.topMargin: 12 }
        Label {
            visible: root.projects.length === 0
            text: qsTr("None yet. A project you save appears here, with a picture of its view.")
            color: Style.textColor
            font.pixelSize: 11
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            Flow {
                width: parent.width
                spacing: 12
                Repeater {
                    model: root.projects
                    Rectangle {
                        required property var modelData
                        width: 220
                        height: 176
                        radius: 6
                        color: cardHover.hovered ? Style.headerColor : Style.panelColor
                        border.color: cardHover.hovered ? Style.highlightColor : "transparent"

                        ToolTip.text: modelData.file
                        ToolTip.visible: cardHover.hovered
                        ToolTip.delay: 700

                        Column {
                            anchors.fill: parent
                            anchors.margins: 6
                            spacing: 4
                            Rectangle {
                                width: parent.width
                                height: 124
                                color: Style.consoleBackground
                                Image {
                                    anchors.fill: parent
                                    visible: modelData.preview !== ""
                                    source: modelData.preview
                                    // Replaced at each save, under the same name
                                    cache: false
                                    asynchronous: true
                                    fillMode: Image.PreserveAspectFit
                                }
                                Label {
                                    anchors.centerIn: parent
                                    visible: modelData.preview === ""
                                    text: qsTr("No picture yet")
                                    color: Style.textColor
                                    font.pixelSize: 10
                                }
                            }
                            Label { text: modelData.name; width: parent.width; elide: Text.ElideRight; color: Style.white; font.pixelSize: 12; font.bold: true }
                            Label { text: modelData.modified; color: Style.textColor; font.pixelSize: 9 }
                        }
                        HoverHandler { id: cardHover }
                        TapHandler { onTapped: ProjectManager.openProject(modelData.file) }
                    }
                }
            }
        }
    }

    Popup {
        id: folderPopup
        anchors.centerIn: parent
        width: Math.min(520, root.width - 40)
        modal: true
        background: Rectangle { color: Style.backgroundColor; border.color: Style.headerColor; radius: 8 }
        contentItem: ColumnLayout {
            spacing: 8
            Label { text: qsTr("New projects are created in:"); color: Style.textColor; font.pixelSize: 11 }
            ProjectsFolderField { Layout.fillWidth: true }
        }
    }

    FileDialog {
        id: openDialog
        title: qsTr("Open Project")
        nameFilters: ["Ryujin project files (*.foam)", "All files (*)"]
        onAccepted: ProjectManager.openProject(ConfigManager.localPath(selectedFile))
    }
}
