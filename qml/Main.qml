import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import AppConfig
import "."

import MeshWorkflow
import ReadSTL

ApplicationWindow {
    id: mainWindow
    width: 1000
    height: 700
    visible: true
    title: ProjectManager.hasProject
        ? "Ryujin — " + ProjectManager.projectName + (ProjectManager.isModified ? " •" : "")
        : "Ryujin"

    // Applied when the mesh arrives: an earlier mesh's removal is reported first,
    // and that brings the geometry back
    property bool hideGeometryWithMesh: false

    readonly property bool meshImported: MeshWorkflow.importedMesh.file !== undefined
    onMeshImportedChanged: {
        if (meshImported && projectDock.currentTab === "hexmesh") {
            projectDock.currentTab = "mesh"
            propertiesPanel.currentTab = "mesh"
        }
    }

    Material.theme: Style.isDark ? Material.Dark : Material.Light
    // Material.accent: "Orange"

    // --- Top Menu Bar ---
    menuBar: TopMenuBar {
        onImportStlRequested: function(path) {
            ReadSTL.read(workspaceArea.vtkViewport, path)
        }
        onNewProjectRequested: newProjectDialog.open()
    }

    SplitView {
        anchors.fill: parent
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
                    hexMeshEnabled: !mainWindow.meshImported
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
                locationKeysEnabled: propertiesPanel.snappyShowing
            }

            Console {
                SplitView.preferredHeight: isVisible ? 150 : 20
                SplitView.minimumHeight: 20
                SplitView.maximumHeight: 500
            }
        }
    }

    NewProjectDialog {
        id: newProjectDialog
    }

    ErrorDialog {
        id: errorDialog
    }

    OverwriteDialog {
        id: overwriteDialog
        onAccepted: MeshWorkflow.confirmOverwrite()
    }

    Connections {
        target: ProjectManager
        function onErrorOccurred(message) {
            errorDialog.text = message;
            errorDialog.open();
        }
        // Includes a new project, which has any STLs imported before it existed
        function onProjectOpened() {
            workspaceArea.vtkViewport.clearActors()
            for (const path of ProjectManager.geometryFiles())
                workspaceArea.vtkViewport.showProjectStl(path)
            workspaceArea.vtkViewport.setGeometryVisible(true)
            mainWindow.hideGeometryWithMesh = MeshWorkflow.hasSnappyMesh
        }
    }

    Connections {
        target: ConfigManager
        function onOpenFoamPathValidationFailed(error) {
            errorDialog.text = error;
            errorDialog.open();
        }
    }

    Connections {
        target: workspaceArea.vtkViewport
        function onActorListChanged(ids) {
            console.log("[DBG] Main: onActorListChanged received, ids=", JSON.stringify(ids))
            propertiesPanel.updateActorList(ids)
        }
        function onActorBoundsChanged(bounds) {
            MeshWorkflow.setStlBounds(bounds)
        }
        function onBlockFaceDragged(side, position) {
            MeshWorkflow.moveFace(side, position)
        }
        function onLocationDragged(axis, position) {
            MeshWorkflow.moveLocation(axis, position)
        }
        function onStlImported(path) {
            ProjectManager.addGeometry(path)
        }
        function onMeshLoaded(mesh) {
            propertiesPanel.meshInfo = mesh
            if (mainWindow.hideGeometryWithMesh)
                workspaceArea.vtkViewport.setGeometryVisible(false)
            mainWindow.hideGeometryWithMesh = false
        }
        function onMeshUnloaded() {
            propertiesPanel.meshInfo = null
            // Nothing else shows what the settings apply to
            workspaceArea.vtkViewport.setGeometryVisible(true)
        }
        function onMeshLoadFailed(message) {
            propertiesPanel.meshInfo = null
            errorDialog.text = message;
            errorDialog.open();
        }
    }

    Connections {
        target: MeshWorkflow
        function onDomainChanged() {
            workspaceArea.vtkViewport.setBlockPreview(MeshWorkflow.preview)
        }
        function onErrorOccurred(message) {
            errorDialog.text = message;
            errorDialog.open();
        }
        function onOverwriteConfirmationRequired(file, change) {
            overwriteDialog.file = file;
            overwriteDialog.change = change;
            overwriteDialog.open();
        }
        function onMeshReady(caseDirectory) {
            workspaceArea.vtkViewport.loadMesh(caseDirectory)
        }
        function onSnappyFinished() {
            mainWindow.hideGeometryWithMesh = true
        }
        function onMeshCleared() {
            workspaceArea.vtkViewport.clearMesh()
        }
    }
}
