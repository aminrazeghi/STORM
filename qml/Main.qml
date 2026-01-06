import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import AppConfig
import "."

import Vtk 1.0 as Vtk

ApplicationWindow {
    id: mainWindow
    width: 1000
    height: 700
    visible: true
    title: qsTr("OpenFAOM GUI")

    Material.theme: ConfigManager.isDarkMode ? Material.Dark : Material.Light
    // Material.accent: "Orange"

    // --- Top Menu Bar ---
    menuBar: TopMenuBar {
        visible: !welcomeScreen.visible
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
            orientation: Qt.Horizontal
            handle: Rectangle {
                implicitWidth: 1
                color: Style.handleColor
            }
            // left panel
            ProjectPanel {
                SplitView.preferredWidth: 200
                SplitView.minimumWidth: 150
            }

            // middle panel
            PropertiesPanel {}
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
                SplitView.fillHeight: true
            }

            Console {
                SplitView.preferredHeight: isVisible ? 150 : 20
                SplitView.minimumHeight: 20
                SplitView.maximumHeight: 300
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
