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
    property var stlBounds: ({})

    function showPatchGroups() {
        var groups = {}
        for (const patch of MeshWorkflow.stlPatches) {
            groups[patch.stl] = groups[patch.stl] || []
            groups[patch.stl].push(patch.parts)
        }
        workspaceArea.vtkViewport.setPartGroups(groups)
    }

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
        id: topMenuBar
        onImportStlRequested: function(path) {
            ReadSTL.read(workspaceArea.vtkViewport, path)
        }
        onNewProjectRequested: welcomeScreen.show()
        onWelcomeRequested: welcomeScreen.show()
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
                    onImportGeometryRequested: topMenuBar.chooseStl()
                    onCreatePatchRequested: workspaceArea.createPatch()
                    onRenamePatchRequested: function(patch) { workspaceArea.renamePatch(patch) }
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
                locationKeysEnabled: propertiesPanel.snappyShowing && propertiesPanel.showLocationArrows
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
    }

    // After a moment, for the view to show what just changed
    Timer {
        id: previewTimer
        interval: 400
        onTriggered: {
            const viewport = workspaceArea.vtkViewport
            const path = ProjectManager.previewImagePath()
            if (path === "" || viewport.width <= 0 || viewport.height <= 0)
                return
            viewport.grabToImage(function(result) { result.saveToFile(path) },
                                 Qt.size(480, Math.round(480 * viewport.height / viewport.width)))
        }
    }

    ErrorDialog {
        id: errorDialog
    }

    StlUnitDialog {
        id: stlUnitDialog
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
        function onProjectSaved() {
            previewTimer.restart()
        }
        function onProjectOpened() {
            previewTimer.stop()
            welcomeScreen.visible = false
            workspaceArea.vtkViewport.clearActors()
            mainWindow.showPatchGroups()
            for (const path of ProjectManager.geometryFiles())
                workspaceArea.vtkViewport.showProjectStl(path)
            workspaceArea.vtkViewport.setGeometryVisible(true)
            workspaceArea.vtkViewport.setMeshStyle("transparent")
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
            mainWindow.stlBounds = bounds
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
            if (ProjectManager.hasProject) {
                const id = path.split("/").pop().replace(/\.[^.]*$/, "")
                stlUnitDialog.start(id, mainWindow.stlBounds[id])
            }
        }
        function onMeshLoaded(mesh) {
            propertiesPanel.meshInfo = mesh
            if (mainWindow.hideGeometryWithMesh) {
                workspaceArea.vtkViewport.setGeometryVisible(false)
                workspaceArea.vtkViewport.setMeshStyle("shaded")
            }
            mainWindow.hideGeometryWithMesh = false
            // The save that came with generating it happened before it appeared
            if (ProjectManager.hasProject)
                previewTimer.restart()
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
        function onStlPatchesChanged() {
            mainWindow.showPatchGroups()
        }
        function onStlEdited(path) {
            workspaceArea.vtkViewport.showProjectStl(path)
        }
        function onSnappyFinished() {
            mainWindow.hideGeometryWithMesh = true
        }
        function onMeshCleared() {
            workspaceArea.vtkViewport.clearMesh()
            workspaceArea.vtkViewport.setMeshStyle("transparent")
        }
    }
}
