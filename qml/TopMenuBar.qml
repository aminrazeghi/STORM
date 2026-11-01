import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import AppConfig
import ShellRunner
import FoamJobRunner
import ReadSTL

MenuBar {
    signal importStlRequested(string path)
    function chooseStl() { stlFileDialog.open() }
    signal newProjectRequested()
    signal welcomeRequested()

    background: Rectangle {
        color: Style.panelColor
    }

    delegate: MenuBarItem {
        id: menuBarItem
        contentItem: Text {
            text: menuBarItem.text
            font: menuBarItem.font
            opacity: enabled ? 1.0 : 0.3
            color: Style.textColor
            horizontalAlignment: Text.AlignLeft
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            implicitWidth: 40
            implicitHeight: 40
            opacity: enabled ? 1 : 0.3
            color: menuBarItem.highlighted ? Style.highlightColor : "transparent"
        }
    }

    Menu {
        title: qsTr("File")
        delegate: MenuItem {
            id: menuItem
            implicitWidth: 200
            implicitHeight: 40

            arrow: Canvas {
                x: parent.width - width
                implicitWidth: 40
                implicitHeight: 40
                visible: menuItem.subMenu
                onPaint: {
                    var ctx = getContext("2d");
                    ctx.fillStyle = menuItem.highlighted ? "#ffffff" : Style.textColor;
                    ctx.moveTo(15, 15);
                    ctx.lineTo(width - 15, height / 2);
                    ctx.lineTo(15, height - 15);
                    ctx.closePath();
                    ctx.fill();
                }
            }

            indicator: Item {
                implicitWidth: 40
                implicitHeight: 40
                Rectangle {
                    width: 26
                    height: 26
                    anchors.centerIn: parent
                    visible: menuItem.checkable
                    border.color: Style.textColor
                    radius: 3
                    Rectangle {
                        width: 14
                        height: 14
                        anchors.centerIn: parent
                        visible: menuItem.checked
                        color: Style.textColor
                        radius: 2
                    }
                }
            }

            contentItem: Text {
                leftPadding: menuItem.indicator.width
                rightPadding: menuItem.arrow.width
                text: menuItem.text
                font: menuItem.font
                opacity: enabled ? 1.0 : 0.3
                color: menuItem.highlighted ? "#ffffff" : Style.textColor
                horizontalAlignment: Text.AlignLeft
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }

            background: Rectangle {
                implicitWidth: 200
                implicitHeight: 40
                opacity: enabled ? 1 : 0.3
                color: menuItem.highlighted ? Style.highlightColor : "transparent"
            }
        }
        background: Rectangle {
            implicitWidth: 200
            implicitHeight: 40
            color: Style.panelColor
            border.color: Style.headerColor
            radius: 2
        }

        ShortcutMenuItem {
            hint: "Ctrl+N"
            text: qsTr("&New Project")
            icon.name: "document-new"
            onTriggered: newProjectRequested()
        }
        ShortcutMenuItem {
            hint: "Ctrl+O"
            text: qsTr("&Open Project")
            icon.name: "document-open"
            onTriggered: openProjectDialog.open()
        }
        ShortcutMenuItem {
            hint: "Ctrl+S"
            text: qsTr("&Save")
            icon.name: "document-save"
            enabled: ProjectManager.hasProject
            onTriggered: ProjectManager.saveProject()
        }
        MenuItem {
            text: qsTr("Save &As…")
            icon.name: "document-save-as"
            enabled: ProjectManager.hasProject
            onTriggered: saveProjectAsDialog.open()
        }
        MenuItem {
            text: qsTr("&Welcome Screen")
            onTriggered: welcomeRequested()
        }
        MenuSeparator {
            contentItem: Rectangle {
                implicitWidth: 200
                implicitHeight: 1
                color: Style.headerColor
            }
        }
        Menu {
            title: qsTr("Import")
            icon.name: "document-import"
            ShortcutMenuItem {
                hint: "Ctrl+I"
                text: qsTr("stl")
                onTriggered: stlFileDialog.open()
            }
            MenuItem {
                text: qsTr("step")
            }
        }

        Menu {
            title: qsTr("Import Mesh")
            icon.name: "document-import"
            MenuItem {
                text: qsTr("OpenFOAM Mesh")
            }
            MenuItem {
                text: qsTr("Fluent Mesh")
            }
            MenuItem {
                text: qsTr("inv")
            }
        }
        MenuSeparator {
            contentItem: Rectangle {
                implicitWidth: 200
                implicitHeight: 1
                color: Style.headerColor
            }
        }
        MenuItem {
            text: qsTr("&Preferences")
            icon.name: "preferences-system"
            onTriggered: preferencesDialog.show()
        }

        PreferencesDialog {
            id: preferencesDialog
        }
        MenuSeparator {
            contentItem: Rectangle {
                implicitWidth: 200
                implicitHeight: 1
                color: Style.headerColor
            }
        }
        MenuItem {
            text: qsTr("E&xit")
            icon.name: "application-exit"
        }
    }
    Menu {
        title: qsTr("Edit")
    }
    Menu {
        title: qsTr("View")
    }
    Menu {
        title: qsTr("Tools")
        MenuItem {
            text: qsTr("Run 'cat ~/.zshrc'")
            onTriggered: ShellRunner.run("sleep 2; cat ~/.zshrc")
        }
        MenuItem {
            text: qsTr("Check OpenFOAM")
            enabled: !FoamJobRunner.running
            onTriggered: FoamJobRunner.run("blockMesh", ["-help"], ProjectManager.caseDirectory)
        }
    }
    Menu {
        title: qsTr("Help")
        MenuItem {
            text: qsTr("&About")
            onTriggered: aboutDialog.show()
        }
    }

    AboutDialog {
        id: aboutDialog
    }

    FileDialog {
        id: stlFileDialog
        title: qsTr("Please choose an STL file")
        nameFilters: ["STL files (*.stl)", "All files (*)"]
        onAccepted: {
            var path = selectedFile.toString();
            importStlRequested(path)
        }
    }

    FileDialog {
        id: openProjectDialog
        title: qsTr("Open Project")
        nameFilters: ["Ryujin project files (*.foam)", "All files (*)"]
        onAccepted: {
            var path = ConfigManager.localPath(selectedFile);
            ProjectManager.openProject(path);
        }
    }

    FileDialog {
        id: saveProjectAsDialog
        title: qsTr("Save Project As")
        fileMode: FileDialog.SaveFile
        nameFilters: ["Ryujin project files (*.foam)", "All files (*)"]
        defaultSuffix: "foam"
        onAccepted: {
            var path = ConfigManager.localPath(selectedFile);
            ProjectManager.saveProjectAs(path);
        }
    }

    Shortcut {
        sequence: "Ctrl+N"
        onActivated: newProjectRequested()
    }

    Shortcut {
        sequence: "Ctrl+O"
        onActivated: openProjectDialog.open()
    }

    Shortcut {
        sequence: "Ctrl+I"
        onActivated: stlFileDialog.open()
    }

    Shortcut {
        sequence: "Ctrl+S"
        onActivated: {
            if (ProjectManager.hasProject) ProjectManager.saveProject();
        }
    }
}
