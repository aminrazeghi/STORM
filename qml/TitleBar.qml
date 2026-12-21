import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import AppConfig
import FoamJobRunner
import History
import ReadSTL
import Updates
import "."

// The window's own title bar, and the file actions it and the welcome screen share
Rectangle {
    id: root

    required property var window
    signal importStlRequested(string path)
    signal newProjectRequested()
    signal welcomeRequested()
    signal undoRequested()
    signal exportRequested()
    // A notice for the main window to show, such as a check for updates asked for by hand
    signal noticeRequested(string heading, string message)

    function chooseStl() { stlFileDialog.open() }
    function chooseProject() { openProjectDialog.open() }
    function chooseSaveAs() { saveProjectAsDialog.open() }
    function showPreferences() { preferencesDialog.show() }
    function showAbout() { aboutDialog.show() }
    function toggleMaximized() {
        if (window.visibility === Window.Maximized)
            window.showNormal()
        else
            window.showMaximized()
    }

    implicitHeight: 30
    color: Style.titleBarColor

    DragHandler {
        target: null
        onActiveChanged: if (active) root.window.startSystemMove()
    }
    TapHandler {
        onDoubleTapped: root.toggleMaximized()
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        spacing: 6

        Image {
            source: "../icons/icons/storm_icon.svg"
            visible: status === Image.Ready
            sourceSize: Qt.size(18, 18)
            Layout.preferredWidth: 18
            Layout.preferredHeight: 18
        }
        Text { text: "STORM"; color: Style.white; font.pixelSize: 13; font.bold: true }
        TitleBarButton {
            icon.source: "../icons/view-home.svg"
            tip: qsTr("Welcome screen")
            onClicked: root.welcomeRequested()
        }
        Rectangle { implicitWidth: 1; implicitHeight: 18; color: Style.handleColor }
        ToolButton {
            id: fileButton
            implicitHeight: 26
            text: qsTr("File")
            font.pixelSize: 13
            onClicked: fileMenu.popup(fileButton, 0, fileButton.height)
            contentItem: Text { text: fileButton.text; font: fileButton.font; color: Style.white; verticalAlignment: Text.AlignVCenter }
            background: Rectangle { radius: 4; color: fileButton.hovered ? Style.hoverColor : "transparent" }
        }
        TitleBarButton {
            icon.source: "../icons/app-save.svg"
            tip: qsTr("Save (Ctrl+S)")
            enabled: ProjectManager.hasProject
            opacity: enabled ? 1 : 0.4
            onClicked: ProjectManager.saveChanges()
        }
        TitleBarButton {
            icon.source: "../icons/app-undo.svg"
            tip: History.undoLabel === "" ? qsTr("Nothing to undo")
                 : History.canUndo ? qsTr("Undo %1 (Ctrl+Z)").arg(History.undoLabel)
                 : History.undoBlockedReason
            enabled: ProjectManager.hasProject && History.canUndo
            opacity: enabled ? 1 : 0.4
            onClicked: root.undoRequested()
        }
        Rectangle { implicitWidth: 1; implicitHeight: 18; color: Style.handleColor }
        Rectangle {
            visible: ProjectManager.hasProject
            implicitWidth: projectName.implicitWidth + 20
            implicitHeight: 22
            radius: 4
            color: Style.hoverColor
            Text {
                id: projectName
                anchors.centerIn: parent
                text: ProjectManager.projectName + (ProjectManager.hasChangesSinceSave ? " •" : "")
                color: Style.white
                font.pixelSize: 12
                font.bold: true
            }
        }
        Item { Layout.fillWidth: true }
        TitleBarButton {
            icon.source: "../icons/app-settings.svg"
            tip: qsTr("Preferences")
            onClicked: root.showPreferences()
        }
        TitleBarButton {
            id: helpButton
            icon.source: "../icons/app-help.svg"
            tip: qsTr("Help")
            onClicked: helpMenu.popup(helpButton, 0, helpButton.height)
        }
        UpdateBadge { Layout.leftMargin: 6 }
        Text { text: "v" + aboutDialog.version; color: Style.textColor; font.pixelSize: 10; leftPadding: 6; rightPadding: 14 }
        TitleBarButton {
            implicitWidth: 40
            icon.source: "../icons/app-minimize.svg"
            tip: qsTr("Minimize")
            onClicked: root.window.showMinimized()
        }
        TitleBarButton {
            implicitWidth: 40
            icon.source: "../icons/app-maximize.svg"
            tip: qsTr("Maximize")
            onClicked: root.toggleMaximized()
        }
        TitleBarButton {
            implicitWidth: 44
            closes: true
            icon.source: "../icons/app-close.svg"
            tip: qsTr("Close")
            onClicked: root.window.close()
        }
    }

    Menu {
        id: fileMenu
        width: 340
        ShortcutMenuItem { hint: "Ctrl+N"; text: qsTr("&New Project"); onTriggered: root.newProjectRequested() }
        ShortcutMenuItem { hint: "Ctrl+O"; text: qsTr("&Open Project"); onTriggered: root.chooseProject() }
        ShortcutMenuItem { hint: "Ctrl+S"; text: qsTr("&Save"); enabled: ProjectManager.hasProject; onTriggered: ProjectManager.saveChanges() }
        MenuItem { text: qsTr("Save &As…"); enabled: ProjectManager.hasProject; onTriggered: root.chooseSaveAs() }
        MenuItem { text: qsTr("&Welcome Screen"); onTriggered: root.welcomeRequested() }
        MenuSeparator {}
        ShortcutMenuItem {
            hint: "Ctrl+Z"
            text: History.undoLabel === "" ? qsTr("&Undo") : qsTr("&Undo %1").arg(History.undoLabel)
            enabled: ProjectManager.hasProject && History.canUndo
            onTriggered: root.undoRequested()
        }
        MenuSeparator {}
        ShortcutMenuItem { hint: "Ctrl+I"; text: qsTr("&Import Geometry…"); onTriggered: root.chooseStl() }
        MenuItem { text: qsTr("&Export for HPC…"); enabled: ProjectManager.hasCase; onTriggered: root.exportRequested() }
        MenuSeparator {}
        MenuItem { text: qsTr("&Preferences"); onTriggered: root.showPreferences() }
        MenuSeparator {}
        MenuItem { text: qsTr("E&xit"); onTriggered: root.window.close() }
    }
    Menu {
        id: helpMenu
        width: 200
        MenuItem {
            text: qsTr("Check OpenFOAM")
            enabled: !FoamJobRunner.running
            onTriggered: FoamJobRunner.run("blockMesh", ["-help"], ProjectManager.caseDirectory)
        }
        MenuItem {
            text: Updates.state === "checking" ? qsTr("Checking for Updates…") : qsTr("Check for &Updates…")
            enabled: Updates.state !== "checking"
            onTriggered: Updates.check(true)
        }
        MenuItem { text: qsTr("&About"); onTriggered: root.showAbout() }
    }

    // A newer release is looked for a few seconds after start, unless turned off in
    // Preferences; a check asked for by hand says what it found
    Timer {
        interval: 4000
        running: ConfigManager.checkForUpdates
        onTriggered: Updates.check(false)
    }
    Connections {
        target: Updates
        function onChecked(manual) {
            if (manual)
                root.noticeRequested(qsTr("Check for Updates"),
                                     Updates.available ? Updates.message + " " + (Updates.canInstall ? qsTr("Click Update in the title bar to install it.")
                                                                                                     : qsTr("Click Update in the title bar for its release page."))
                                                       : Updates.message)
        }
    }

    PreferencesDialog { id: preferencesDialog }
    AboutDialog { id: aboutDialog }

    FileDialog {
        id: stlFileDialog
        title: qsTr("Import Geometry")
        // OBJ and STEP become STLs on import; STEP only where this build has OpenCASCADE
        nameFilters: ReadSTL.nameFilters
        onAccepted: root.importStlRequested(selectedFile.toString())
    }
    FileDialog {
        id: openProjectDialog
        title: qsTr("Open Project")
        // .foam: projects from before .storm, renamed as they open
        nameFilters: ["STORM projects (*.storm *.foam)", "All files (*)"]
        onAccepted: ProjectManager.openProject(ConfigManager.localPath(selectedFile))
    }
    FileDialog {
        id: saveProjectAsDialog
        title: qsTr("Save Project As")
        fileMode: FileDialog.SaveFile
        nameFilters: ["STORM projects (*.storm)", "All files (*)"]
        defaultSuffix: "storm"
        onAccepted: ProjectManager.saveProjectAs(ConfigManager.localPath(selectedFile))
    }

    Shortcut { sequence: "Ctrl+N"; onActivated: root.newProjectRequested() }
    Shortcut { sequence: "Ctrl+O"; onActivated: root.chooseProject() }
    Shortcut { sequence: "Ctrl+I"; onActivated: root.chooseStl() }
    Shortcut {
        sequences: [StandardKey.Undo]
        onActivated: if (ProjectManager.hasProject && History.canUndo) root.undoRequested()
    }
    Shortcut {
        sequence: "Ctrl+S"
        onActivated: if (ProjectManager.hasProject) ProjectManager.saveChanges()
    }
}
