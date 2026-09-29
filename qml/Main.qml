import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import AppConfig
import "."

import ReadSTL

ApplicationWindow {
    id: mainWindow
    width: 1000
    height: 700
    visible: true
    title: ProjectManager.hasProject
        ? "STORM — " + ProjectManager.projectName + (ProjectManager.isModified ? " •" : "")
        : "STORM"

    Material.theme: Style.isDark ? Material.Dark : Material.Light
    // Material.accent: "Orange"

    // --- Top Menu Bar ---
    menuBar: TopMenuBar {
        visible: !welcomeScreen.visible
        onImportStlRequested: function(path) {
            ReadSTL.read(workspaceArea.vtkViewport, path)
        }
        onNewProjectRequested: {
            welcomeScreen.visible = true;
            welcomeScreen.showSolvers();
        }
    }

    SplitView {
        anchors.fill: parent
        visible: !welcomeScreen.visible
        orientation: Qt.Horizontal
        handle: Rectangle {
            implicitWidth: 1
            color: Style.handleColor
        }

        Rectangle {
            SplitView.preferredWidth: parent.width * 0.2
            SplitView.minimumWidth: 250
            SplitView.maximumWidth: 650
            color: Style.handleColor

            Row {
                anchors.fill: parent

                ProjectPanel {
                    id: projectDock
                    width: 64
                    height: parent.height
                    onTabSelected: function(tab) {
                        propertiesPanel.currentTab = tab
                    }
                }

                Rectangle {
                    width: 1
                    height: parent.height
                    color: Style.handleColor
                }

                PropertiesPanel {
                    id: propertiesPanel
                    width: parent.width - projectDock.width - 1
                    height: parent.height
                    vtkViewport: workspaceArea.vtkViewport
                }
            }
        }

        SplitView {
            SplitView.fillWidth: true
            orientation: Qt.Vertical
            handle: Rectangle {
                implicitHeight: 1
                color: Style.handleColor
            }

            // right panel
            WorkspaceArea {
                id: workspaceArea
                SplitView.fillHeight: true
            }

            Console {
                SplitView.preferredHeight: isVisible ? 150 : 20
                SplitView.minimumHeight: 20
                SplitView.maximumHeight: 500
            }
        }
    }

    WelcomeScreen {
        id: welcomeScreen
        anchors.fill: parent
        visible: true // Default to visible, logic below will adjust
        onFinished: {
            visible = false;
        }
    }

    Connections {
        target: workspaceArea.vtkViewport
        function onActorListChanged(ids) {
            console.log("[DBG] Main: onActorListChanged received, ids=", JSON.stringify(ids))
            propertiesPanel.updateActorList(ids)
        }
    }

    Component.onCompleted: {
        if (ConfigManager.openFoamPath === "") {
            welcomeScreen.showSetup();
        } else {
            welcomeScreen.showProjects();
        }
    }
}
