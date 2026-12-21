import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import "."

// Laid over the main layout: starts a project, or reopens a previous one
Rectangle {
    id: root
    color: Style.backgroundColor

    property var projects: []
    // The bundled examples, each opened as a copy
    readonly property var examples: ProjectManager.examples()
    // A geometry file from the command line, for the next project
    property string pendingFile: ""
    signal pendingFileDropped()
    signal openRequested()
    signal saveAsRequested()
    signal preferencesRequested()
    signal aboutRequested()
    // A previous project's export, asked for from its menu once it is open
    signal exportRequested(bool zip)

    function exportProject(file, zip) {
        if (ProjectManager.filePath !== file && !ProjectManager.openProject(file))
            return
        root.visible = false
        Qt.callLater(function() { root.exportRequested(zip) })
    }

    function refresh() {
        projects = ConfigManager.previousProjects()
    }
    function show() {
        visible = true
        refresh()
        forceActiveFocus()
    }
    // A name to start from, such as the pending file's
    function startNew(name) {
        nameField.text = name || ""
        errorLabel.text = ""
        options.reset()
        newDialog.open()
        nameField.forceActiveFocus()
    }
    function create() {
        const name = nameField.text.trim()
        if (name === "" || !options.acceptable)
            return
        if (!ConfigManager.ensureProjectsDirectory()) {
            errorLabel.text = qsTr("Cannot create the folder %1").arg(ConfigManager.projectsDirectory)
            return
        }
        errorLabel.text = ""
        newDialog.close()
        ProjectManager.newProject(ConfigManager.projectsDirectory, name, "", options.meshProcessors, options.solverProcessors, options.writeSettings)
    }

    // Asks how many processes it uses, then makes the project
    function openExample(id) {
        for (let i = 0; i < root.examples.length; ++i) {
            if (root.examples[i].id === id) {
                exampleDialog.ask(root.examples[i])
                return
            }
        }
    }
    function createFromExample(id, meshProcessors, solverProcessors) {
        if (!ConfigManager.ensureProjectsDirectory()) {
            ProjectManager.errorOccurred(qsTr("Cannot create the folder %1").arg(ConfigManager.projectsDirectory))
            return
        }
        ProjectManager.newProjectFromExample(ConfigManager.projectsDirectory, id, meshProcessors, solverProcessors)
    }

    Component.onCompleted: show()
    Connections {
        target: ConfigManager
        function onProjectsDirectoryChanged() { root.refresh() }
        function onRecentProjectsChanged() { root.refresh() }
    }
    Keys.onEscapePressed: if (ProjectManager.hasProject) root.visible = false

    // Nothing reaches the layout underneath
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: function(wheel) { wheel.accepted = true }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.preferredWidth: 215
            Layout.fillHeight: true
            color: Style.sidebar

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 9
                anchors.topMargin: 18
                spacing: 2

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 10
                    Layout.bottomMargin: 14
                    visible: ProjectManager.hasProject
                    spacing: 10
                    Text { text: "‹"; color: "#ffffff"; font.pixelSize: 20 }
                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Back to <b>%1</b>").arg(ProjectManager.projectName)
                        textFormat: Text.StyledText
                        color: "#ffffff"
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                    Rectangle {
                        implicitWidth: 26
                        implicitHeight: 16
                        radius: 3
                        color: "transparent"
                        border.color: "#a9c2de"
                        Text { anchors.centerIn: parent; text: "Esc"; color: "#ffffff"; font.family: "monospace"; font.pixelSize: 9 }
                    }
                    TapHandler { onTapped: root.visible = false }
                }

                WelcomeSideItem { label: qsTr("Start"); selected: true }
                WelcomeSideItem { label: qsTr("New"); shortcut: "Ctrl+N"; onClicked: root.startNew() }
                WelcomeSideItem { label: qsTr("Open"); shortcut: "Ctrl+O"; onClicked: root.openRequested() }
                Rectangle { Layout.fillWidth: true; Layout.margins: 10; implicitHeight: 1; color: Style.sidebarLine }
                WelcomeSideItem {
                    label: qsTr("Save")
                    shortcut: "Ctrl+S"
                    available: ProjectManager.hasProject
                    onClicked: ProjectManager.saveChanges()
                }
                WelcomeSideItem {
                    label: qsTr("Save As")
                    available: ProjectManager.hasProject
                    onClicked: root.saveAsRequested()
                }
                Rectangle { Layout.fillWidth: true; Layout.margins: 10; implicitHeight: 1; color: Style.sidebarLine }
                WelcomeSideItem { label: qsTr("Preferences"); onClicked: root.preferencesRequested() }
                WelcomeSideItem { label: qsTr("About STORM"); onClicked: root.aboutRequested() }
                Item { Layout.fillHeight: true }
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: 0

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 35
                    spacing: 0

                    Text { text: qsTr("Start"); color: Style.white; font.pixelSize: 26; font.bold: true }
                    Text {
                        text: qsTr("Create a simulation, or open a recent project.")
                        color: Style.textColor
                        font.pixelSize: 13
                        Layout.topMargin: 8
                    }
                    PendingImportNote {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 560
                        Layout.topMargin: 16
                        visible: root.pendingFile !== ""
                        file: root.pendingFile
                        onDropRequested: root.pendingFileDropped()
                    }

                    Text { text: qsTr("New"); color: Style.white; font.pixelSize: 14; font.bold: true; Layout.topMargin: 28 }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 14
                        spacing: 13
                        WelcomeCard {
                            title: qsTr("New Project")
                            subtitle: qsTr("Create a new project (Ctrl+N)")
                            iconSource: "../icons/app-new.svg"
                            onClicked: root.startNew()
                        }
                        WelcomeCard {
                            title: qsTr("Open…")
                            subtitle: qsTr("Open a project (Ctrl+O)")
                            iconSource: "../icons/app-open.svg"
                            onClicked: root.openRequested()
                        }
                        Item { Layout.fillWidth: true }
                    }

                    Text {
                        visible: root.examples.length > 0
                        text: qsTr("Examples")
                        color: Style.white
                        font.pixelSize: 14
                        font.bold: true
                        Layout.topMargin: 32
                    }
                    Text {
                        visible: root.examples.length > 0
                        text: qsTr("Each opens as a copy: a new project in your projects folder.")
                        color: Style.textColor
                        font.pixelSize: 11
                        Layout.topMargin: 6
                    }
                    Flow {
                        visible: root.examples.length > 0
                        Layout.fillWidth: true
                        Layout.topMargin: 12
                        spacing: 12
                        Repeater {
                            model: root.examples
                            ExampleCard { onChosen: function(id) { root.openExample(id) } }
                        }
                    }

                    Text { text: qsTr("Recent"); color: Style.white; font.pixelSize: 14; font.bold: true; Layout.topMargin: 32 }
                    Text {
                        visible: root.projects.length === 0
                        text: qsTr("None yet. A project you save appears here, with a picture of its view.")
                        color: Style.textColor
                        font.pixelSize: 11
                        Layout.topMargin: 12
                    }
                    Flow {
                        Layout.fillWidth: true
                        Layout.topMargin: 12
                        spacing: 12
                        Repeater {
                            model: root.projects
                            ProjectCard {
                                onExportRequested: function(file, zip) { root.exportProject(file, zip) }
                                onDeleteRequested: function(file, name) { deleteDialog.ask(file, name) }
                            }
                        }
                    }
                }
            }
        }
    }

    ConfirmDialog {
        id: deleteDialog
        parent: root
        anchors.centerIn: root
        height: 220
        property string file: ""
        function ask(projectFile, name) {
            file = projectFile
            title = qsTr("Delete %1?").arg(name)
            message = qsTr("Moves the project's folder, with its case, mesh, and results, to the Trash:\n%1")
                      .arg(projectFile.substring(0, projectFile.lastIndexOf("/")))
            open()
        }
        confirmText: qsTr("Move to Trash")
        onAccepted: if (ProjectManager.deleteProject(file)) root.refresh()
    }
    // A disk without a Trash, such as some other drives: only for good, if the user agrees
    ConfirmDialog {
        id: deleteForGoodDialog
        parent: root
        anchors.centerIn: root
        height: 220
        property string file: ""
        title: qsTr("Delete permanently?")
        message: qsTr("The project's folder cannot be moved to the Trash on this disk. Delete it permanently? This cannot be undone:\n%1")
                 .arg(file.substring(0, file.lastIndexOf("/")))
        confirmText: qsTr("Delete Permanently")
        onAccepted: if (ProjectManager.deleteProject(file, true)) root.refresh()
    }
    Connections {
        target: ProjectManager
        function onTrashFailed(file) {
            deleteForGoodDialog.file = file
            deleteForGoodDialog.open()
        }
    }

    ExampleOpenDialog {
        id: exampleDialog
        anchors.centerIn: parent
        onChosen: function(id, meshProcessors, solverProcessors) { root.createFromExample(id, meshProcessors, solverProcessors) }
    }

    Dialog {
        id: newDialog
        anchors.centerIn: parent
        width: Math.min(520, root.width - 40)
        modal: true
        title: qsTr("New Project")
        background: Rectangle { color: Style.panelColor; border.color: Style.handleColor; radius: 8 }
        contentItem: ColumnLayout {
            spacing: 8
            Label { text: qsTr("Name"); color: Style.textColor; font.pixelSize: 11 }
            TextField {
                id: nameField
                Layout.fillWidth: true
                color: Style.white
                placeholderText: qsTr("Project name, e.g. cavity_flow")
                placeholderTextColor: Style.mutedText
                background: Rectangle { radius: 4; color: Style.fieldColor; border.color: nameField.activeFocus ? Style.highlightColor : Style.handleColor }
                onAccepted: root.create()
            }
            Label { text: qsTr("New projects are created in:"); color: Style.textColor; font.pixelSize: 11 }
            ProjectsFolderField { Layout.fillWidth: true }
            NewProjectOptions { id: options; Layout.fillWidth: true; Layout.topMargin: 4 }
            Label {
                id: errorLabel
                Layout.fillWidth: true
                visible: text !== ""
                wrapMode: Text.Wrap
                color: Style.errorColor
                font.pixelSize: 11
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 6
                AppButton { text: qsTr("Cancel"); implicitWidth: 80; onClicked: newDialog.close() }
                AppButton {
                    text: qsTr("Create")
                    implicitWidth: 80
                    primary: true
                    enabled: nameField.text.trim() !== "" && options.acceptable
                    onClicked: root.create()
                }
            }
        }
    }
}
