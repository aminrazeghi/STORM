import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import AppConfig
import "."

import Vtk 1.0 as Vtk
import ReadSTL

ApplicationWindow {
    id: mainWindow
    width: 1000
    height: 700
    visible: true
    title: qsTr("STORM")

    Material.theme: ConfigManager.isDarkMode ? Material.Dark : Material.Light
    // Material.accent: "Orange"

    // --- Top Menu Bar ---
    menuBar: TopMenuBar {
        visible: !welcomeScreen.visible
        onImportStlRequested: function(path) {
            ReadSTL.read(workspaceArea.vtkViewport, path)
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

        SplitView {
            SplitView.preferredWidth: 400
            SplitView.minimumWidth: 300
            SplitView.maximumWidth: 600
            orientation: Qt.Vertical
            handle: Rectangle {
                implicitHeight: 1
                color: Style.handleColor
            }
            // top panel
            ProjectPanel {
                SplitView.preferredHeight: 0.5 * parent.height
                SplitView.minimumHeight: 150
            }

            // bottom panel
            PropertiesPanel {
                SplitView.fillHeight: true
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

    Component.onCompleted: {
        if (ConfigManager.openFoamPath === "") {
            welcomeScreen.showSetup();
        } else {
            welcomeScreen.showProjects();
        }
    }
}
