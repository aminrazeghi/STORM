import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import "."

import MeshWorkflow
import History
import Simulation
import Results
import PhysicsSetup
import ReadSTL
import CadGeometry
import FluidDomain
import SplitPlane

ApplicationWindow {
    id: mainWindow
    width: 1400
    height: 860
    minimumWidth: 900
    minimumHeight: 600
    visible: true
    flags: Qt.Window | Qt.FramelessWindowHint
    title: ProjectManager.hasProject
        ? "STORM — " + ProjectManager.projectName + (ProjectManager.hasChangesSinceSave ? " •" : "")
        : "STORM"
    // Seen between the panels, as part of the 3D view
    color: Style.viewBackground

    palette.window: Style.panelColor
    palette.windowText: Style.white
    palette.base: Style.fieldColor
    palette.alternateBase: Style.panelAltColor
    palette.text: Style.white
    palette.button: Style.panelColor
    palette.buttonText: Style.white
    palette.brightText: "#ffffff"
    palette.highlight: Style.highlightColor
    palette.highlightedText: "#ffffff"
    palette.toolTipBase: Style.panelColor
    palette.toolTipText: Style.white
    palette.placeholderText: Style.mutedText
    palette.light: Style.hoverColor
    palette.midlight: Style.hoverColor
    palette.mid: Style.handleColor
    palette.dark: Style.handleColor
    palette.shadow: Style.titleBarColor

    // Applied when the mesh arrives: an earlier mesh's removal is reported first,
    // and that brings the geometry back
    property bool hideGeometryWithMesh: false
    // An example being meshed as it opens: its Run section follows, set up to run
    property bool exampleMeshing: false
    property var stlBounds: ({})
    property var meshInfo: null
    // What the project tree last chose
    property var chosenItem: ({})

    // Every patch's colour comes from its type
    property var patchTypes: ({})
    function updatePatchTypes() {
        patchTypes = MeshWorkflow.patchTypes()
        workspaceArea.vtkViewport.setPatchTypes(patchTypes)
    }
    // A multi-region mesh's regions in the colours of their points
    function updateRegionColors() {
        workspaceArea.vtkViewport.setRegionColors(MeshWorkflow.meshRegions.map(function(region) {
            return { name: region.name, color: region.color }
        }))
    }
    Connections {
        target: MeshWorkflow
        function onSnappyChanged() { mainWindow.updateRegionColors() }
        function onGeometryColorsChanged() { mainWindow.updateGeometryColors() }
    }
    // With several geometries, each in a colour of its own (its region's if it has one),
    // in the view, the CAD, and the project tree
    function updateGeometryColors() {
        workspaceArea.vtkViewport.setGeometryColors(MeshWorkflow.geometryColors)
        CadGeometry.setColors(MeshWorkflow.geometryColors)
    }
    function showPatchGroups() {
        var groups = {}
        for (const patch of MeshWorkflow.stlPatches) {
            groups[patch.stl] = groups[patch.stl] || []
            groups[patch.stl].push({ type: patch.type, parts: patch.parts })
        }
        workspaceArea.vtkViewport.setPartGroups(groups)
        updatePatchTypes()
        updateRegionColors()
        updateGeometryColors()
    }

    // Each tab comes back to the section last shown in it
    property var lastTools: ({ "geometry": "surfaces", "mesh": "", "physics": "solver", "boundaries": "patches",
                               "numerics": "discretization", "run": "controls", "results": "fields" })
    function showTool(tab, tool) {
        lastTools[tab] = tab === "mesh" ? meshTool(tool) : tool
        propertiesPanel.currentTab = tab
        propertiesPanel.currentTool = lastTools[tab]
        if (tab === "mesh")
            Qt.callLater(offerCadConversion)
    }
    // Meshing reads STL: the project's CAD not converted yet, or changed since, is offered
    // for conversion on entering the tab, once for each set of items declined
    property string declinedConversion: ""
    function offerCadConversion() {
        const pending = ProjectManager.cadPendingConversion()
        if (pending.length === 0 || MeshWorkflow.busy || stepImportDialog.visible || pending.join(",") === declinedConversion)
            return
        stepImportDialog.startConversion(pending)
    }
    function showTab(tab) {
        showTool(tab, tab === "mesh" && meshImported ? "import" : lastTools[tab])
    }
    // A Meshing section the method in use has: the shared ones, or the method's own;
    // another method's, or none yet, goes to the overview, which shows the method's card
    function meshTool(tool) {
        // Surface and Layers were sections of their own before Patches held them
        if (tool === "surface" || tool === "layers")
            tool = "patches"
        const own = MeshWorkflow.meshingTools.find(function(entry) { return entry.id === tool })
        if (tool === "import" || tool === "quality" || tool === "overview" || (own && own.enabled))
            return tool
        return meshImported ? "import" : "overview"
    }
    // Asks first when the mesh in the case came from the other method
    property string pendingMethod: ""
    // A geometry file given on the command line (Application.cpp), imported into the project
    // it asked for, or else the first project created or opened
    property string pendingGeometry: startupGeometry
    function importGeometryFile(path) {
        // A STEP file stays CAD, for extracting its fluid domain, and becomes an STL for
        // meshing; without fluidx, its tessellation is asked and it becomes an STL now
        if (ReadSTL.isStep(path) && CadGeometry.keepsCad)
            ProjectManager.importCad(path)
        else if (ReadSTL.isStep(path))
            stepImportDialog.start(path)
        else
            ReadSTL.read(workspaceArea.vtkViewport, path)
    }
    Component.onCompleted: Qt.callLater(function() {
        CadGeometry.viewport = workspaceArea.vtkViewport
        FluidDomain.viewport = workspaceArea.vtkViewport
        SplitPlane.viewport = workspaceArea.vtkViewport
        if (startupError !== "") {
            errorDialog.notify(qsTr("Cannot Start As Asked"), startupError)
        } else if (startupOpen !== "") {
            // A refusal is shown as any is
            ProjectManager.openProject(startupOpen)
        } else if (startupProject.name) {
            // Default write settings; a refusal is shown as any is
            ProjectManager.newProject(startupProject.parent, startupProject.name, "",
                                      startupProject.meshProcessors, startupProject.solverProcessors)
        } else if (mainWindow.pendingGeometry !== "") {
            // A new project, named after the file, is the usual reason to start with one
            const base = mainWindow.pendingGeometry.split("/").pop().replace(/\.[^.]*$/, "")
            welcomeScreen.startNew(base.replace(/[^A-Za-z0-9_.-]/g, "_"))
        }
    })
    function chooseMethod(method) {
        const warning = MeshWorkflow.methodSwitchWarning(method)
        if (warning !== "") {
            pendingMethod = method
            methodSwitchDialog.message = warning
            methodSwitchDialog.open()
        } else {
            switchMethod(method)
        }
    }
    function switchMethod(method) {
        if (MeshWorkflow.setMeshingMethod(method))
            showTool("mesh", propertiesPanel.currentTab === "mesh" ? propertiesPanel.currentTool : lastTools["mesh"])
    }
    // The Geometry tab's sections that act on one STL, which follows what is chosen
    readonly property var stlTools: ["fluid-domain", "split", "check", "clean", "subset", "split-plane", "split-plane:cad", "convert-cad"]
    function showStlTool(tool, id) {
        if (tool === "convert-cad") {
            convertCadNow([id], "", "")
            return
        }
        // The fluid domain is a CAD part's; Split by Plane takes either, a CAD item's menu
        // saying which
        const cad = tool === "fluid-domain" || tool === "split-plane:cad"
        if (tool === "split-plane:cad")
            tool = "split-plane"
        if (id)
            chosenItem = { kind: cad ? "cad" : "stl", id: id }
        showTool("geometry", tool)
    }

    // ── CAD to STL when a tool needs it ──
    // The tool to open once the conversion is done, and the item it was for
    property string toolAfterConversion: ""
    function convertCadNow(ids, why, tool) {
        if (ids.length === 0 || MeshWorkflow.busy)
            return
        toolAfterConversion = tool
        stepImportDialog.startConversion(ids, why)
    }
    readonly property var stlOnlyTools: ({
        "split": qsTr("Split by Angle"), "check": qsTr("Check"), "clean": qsTr("Clean"),
        "subset": qsTr("Subset"), "create-patch": qsTr("Create Patch")
    })
    // A tool that works on STL, asked for while the chosen item, or all the geometry, is CAD
    // not converted yet: offers to convert it now, then opens the tool. True if it asked.
    function offerConversionFor(tool) {
        if (!stlOnlyTools.hasOwnProperty(tool))
            return false
        const pending = ProjectManager.cadPendingConversion()
        let ids = []
        if (chosenItem.kind === "cad" && pending.indexOf(chosenItem.id) >= 0)
            ids = [chosenItem.id]
        else if (propertiesPanel.actorModel.count === 0)
            ids = pending
        if (ids.length === 0)
            return false
        convertCadNow(ids, qsTr("%1 works on STL, and %2 is kept as CAD. Convert it to STL now, then %1 opens on it.")
                               .arg(stlOnlyTools[tool]).arg(ids.join(", ")), tool)
        return true
    }
    function chooseTool(tab, tool) {
        if (tab === "geometry" && offerConversionFor(tool))
            return
        showTool(tab, tool)
    }
    function runAction(action) {
        switch (action) {
        case "import-stl": titleBar.chooseStl(); break
        case "parameters":
            if (ProjectManager.hasCase)
                parametersDialog.open()
            break
        case "convert-cad":
            declinedConversion = ""
            offerCadConversion()
            break
        case "create-patch":
            if (offerConversionFor("create-patch"))
                break
            if (workspaceArea.vtkViewport.selectedParts.length > 0)
                workspaceArea.createPatch()
            else
                showTool("geometry", "surfaces")
            break
        case "generate": MeshWorkflow.generateWithMethod(); break
        case "check-mesh":
            MeshWorkflow.checkMesh()
            showTool("mesh", "quality")
            break
        case "delete-mesh": propertiesPanel.requestDeleteMesh(); break
        case "paraview": Results.openInParaView(); break
        case "monitor-graphs":
            graphsShown = !graphsShown
            if (graphsShown && propertiesPanel.currentTab !== "run")
                showTool("run", lastTools["run"] || "monitors")
            break
        }
    }
    function chooseItem(item) {
        chosenItem = item
        switch (item.kind) {
        case "geometry": case "stl": case "patch": case "part": case "cad":
            // A section acting on one STL stays open, to act on what was chosen
            if (propertiesPanel.currentTab !== "geometry" || stlTools.indexOf(propertiesPanel.currentTool) < 0)
                showTool("geometry", "surfaces")
            break
        case "mesh":
            showTool("mesh", "quality")
            break
        case "section":
            showTool(item.tab, item.tool)
            break
        case "bcPatch":
            showTool("boundaries", "patches")
            break
        case "parameters":
            parametersDialog.open()
            break
        }
    }

    readonly property bool meshImported: MeshWorkflow.importedMesh.file !== undefined
    onMeshImportedChanged: {
        if (meshImported && propertiesPanel.currentTab !== "geometry")
            showTool("mesh", "import")
        else if (!meshImported && propertiesPanel.currentTool === "import")
            lastTools["mesh"] = ""
    }

    // A panel's edge goes no further than this leaves room for the view
    property real treeWidth: 250
    property real propertiesWidth: 310
    property real consoleHeight: 150
    // The Run tab's monitor graphs, for the session: shown, their width and height (0 for
    // down to the console), how far from the right edge and below the ribbon, which
    // graphs are folded, and the curves shown or hidden by hand
    property bool graphsShown: true
    property real graphsWidth: 360
    property real graphsHeight: 0
    property real graphsRight: 0
    property real graphsTop: 0
    property var graphsCollapsed: ({})
    property var graphsCurves: ({})

    Item {
        anchors.fill: parent

        TitleBar {
            id: titleBar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            window: mainWindow
            onImportStlRequested: function(path) { mainWindow.importGeometryFile(path) }
            onUndoRequested: mainWindow.undo()
            onExportRequested: exportDialog.openWith(false)
            onNoticeRequested: function(heading, message) { errorDialog.notify(heading, message) }
            onNewProjectRequested: {
                welcomeScreen.show()
                welcomeScreen.startNew()
            }
            onWelcomeRequested: welcomeScreen.show()
        }

        // Behind the panels by their margin, so that the view reaches them on every side
        WorkspaceArea {
            id: workspaceArea
            anchors.left: projectTree.right
            anchors.right: parent.right
            anchors.top: ribbon.bottom
            anchors.bottom: consolePanel.top
            anchors.leftMargin: -6
            anchors.topMargin: -2
            anchors.bottomMargin: -2
            locationKeysEnabled: propertiesPanel.snappyShowing && propertiesPanel.showLocationArrows
            // The gizmo moves left of the graphs when they cover the view's top right
            rightInset: graphsPanel.visible && graphsPanel.y < y + 130 ? Math.max(0, x + width - graphsPanel.x - 6) : 0
            onUndoRequested: mainWindow.undo()
            timeControlsShown: ProjectManager.hasProject && propertiesPanel.currentTab === "results" && Results.hasResults
        }

        Ribbon {
            id: ribbon
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: titleBar.bottom
            anchors.margins: 6
            height: implicitHeight
            currentTab: propertiesPanel.currentTab
            currentTool: propertiesPanel.currentTool
            meshImported: mainWindow.meshImported
            graphsShown: mainWindow.graphsShown
            searchEnabled: !welcomeScreen.visible
            onTabSelected: function(tab) { mainWindow.showTab(tab) }
            onToolSelected: function(tab, tool) { mainWindow.chooseTool(tab, tool) }
            onActionTriggered: function(action) { mainWindow.runAction(action) }
            onMethodChosen: function(method) { mainWindow.chooseMethod(method) }
        }

        ProjectTree {
            id: projectTree
            anchors.left: parent.left
            anchors.top: ribbon.bottom
            anchors.bottom: consolePanel.top
            anchors.margins: 6
            width: mainWindow.treeWidth
            actorModel: propertiesPanel.actorModel
            viewport: workspaceArea.vtkViewport
            meshInfo: mainWindow.meshInfo
            chosen: mainWindow.chosenItem
            graphsShown: mainWindow.graphsShown
            onGraphsToggled: mainWindow.runAction("monitor-graphs")
            onItemChosen: function(item) { mainWindow.chooseItem(item) }
            onRenameStlRequested: function(id, newId) { propertiesPanel.renameStl(id, newId) }
            onRenamePatchRequested: function(patch) { workspaceArea.renamePatch(patch) }
            onStlSectionRequested: function(tool, id) { mainWindow.showStlTool(tool, id) }
            patchTypes: mainWindow.patchTypes

            PanelResizeHandle {
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                anchors.rightMargin: -3
                width: 6
                onDragged: function(delta) {
                    mainWindow.treeWidth = Math.max(190, Math.min(500, mainWindow.treeWidth + delta))
                }
            }
        }

        PropertiesPanel {
            id: propertiesPanel
            anchors.left: projectTree.right
            anchors.top: ribbon.bottom
            anchors.margins: 6
            width: mainWindow.propertiesWidth
            // As tall as its section, up to the console
            height: Math.min(wantedHeight, consolePanel.y - y - 6)
            vtkViewport: workspaceArea.vtkViewport
            chosen: mainWindow.chosenItem
            graphsShown: mainWindow.graphsShown
            stlBounds: mainWindow.stlBounds
            meshInfo: mainWindow.meshInfo
            onCreatePatchRequested: workspaceArea.createPatch()
            onToolRequested: function(tab, tool) { mainWindow.showTool(tab, tool) }
            onActionRequested: function(action) { mainWindow.runAction(action) }
            onStlEditRequested: function(kind, id) {
                if (mainWindow.stlTools.indexOf(kind) >= 0)
                    mainWindow.showStlTool(kind, id)
                else
                    projectTree.openStlEdit(kind, id)
            }

            PanelResizeHandle {
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                anchors.rightMargin: -3
                width: 6
                onDragged: function(delta) {
                    mainWindow.propertiesWidth = Math.max(240, Math.min(650, mainWindow.propertiesWidth + delta))
                }
            }
        }

        // Right of the properties panel, so the run's controls stay in sight; on a window too
        // narrow for both, it narrows to its least and then covers the view only
        MonitorGraphsPanel {
            id: graphsPanel
            readonly property real leftLimit: propertiesPanel.x + propertiesPanel.width + 8
            readonly property real rightLimit: parent.width - 6
            readonly property real topLimit: ribbon.y + ribbon.height + 6
            readonly property real bottomLimit: consolePanel.y - 6
            readonly property real minWidth: 240
            readonly property real minHeight: 140
            visible: mainWindow.graphsShown && propertiesPanel.currentTab === "run" && ProjectManager.hasProject
                     && PhysicsSetup.hasSolver && !welcomeScreen.visible
            width: Math.max(minWidth, Math.min(mainWindow.graphsWidth, rightLimit - leftLimit))
            x: Math.max(Math.min(leftLimit, rightLimit - width), rightLimit - width - mainWindow.graphsRight)
            y: topLimit + Math.max(0, Math.min(mainWindow.graphsTop, bottomLimit - topLimit - minHeight))
            height: Math.max(minHeight, Math.min(mainWindow.graphsHeight > 0 ? mainWindow.graphsHeight : fittedHeight, bottomLimit - y))
            collapsed: mainWindow.graphsCollapsed
            curveChoices: mainWindow.graphsCurves
            onCollapseChanged: function(name, folded) {
                const copy = Object.assign({}, mainWindow.graphsCollapsed)
                copy[name] = folded
                mainWindow.graphsCollapsed = copy
            }
            onAllCollapsed: function(folded) {
                const copy = { "": folded }
                for (const name of names)
                    copy[name] = folded
                mainWindow.graphsCollapsed = copy
            }
            onCurveChoiceChanged: function(key, shown) {
                const copy = Object.assign({}, mainWindow.graphsCurves)
                copy[key] = shown
                mainWindow.graphsCurves = copy
            }
            onMoved: function(dx, dy) {
                // Kept within the room between the properties panel and the right edge
                const room = Math.max(0, rightLimit - leftLimit - width)
                mainWindow.graphsRight = Math.max(0, Math.min(room, (rightLimit - width - x) - dx))
                mainWindow.graphsTop = Math.max(0, Math.min(bottomLimit - topLimit - minHeight, (y - topLimit) + dy))
            }
            onResizedLeft: function(delta) {
                mainWindow.graphsWidth = Math.max(minWidth, Math.min(800, width - delta))
            }
            onResizedBottom: function(delta) {
                mainWindow.graphsHeight = Math.max(minHeight, Math.min(bottomLimit - y, height + delta))
            }
            onCloseRequested: mainWindow.graphsShown = false
        }

        Console {
            id: consolePanel
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: statusLine.top
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            anchors.bottomMargin: 3
            height: isVisible ? mainWindow.consoleHeight : 32

            PanelResizeHandle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: -3
                height: 6
                vertical: true
                enabled: consolePanel.isVisible
                onDragged: function(delta) {
                    mainWindow.consoleHeight = Math.max(70, Math.min(500, mainWindow.consoleHeight - delta))
                }
            }
        }

        StatusLine {
            id: statusLine
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            anchors.bottomMargin: 4
            height: 14
            meshInfo: mainWindow.meshInfo
        }

        WelcomeScreen {
            id: welcomeScreen
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: titleBar.bottom
            anchors.bottom: parent.bottom
            pendingFile: mainWindow.pendingGeometry
            onPendingFileDropped: mainWindow.pendingGeometry = ""
            onOpenRequested: titleBar.chooseProject()
            onSaveAsRequested: titleBar.chooseSaveAs()
            onPreferencesRequested: titleBar.showPreferences()
            onAboutRequested: titleBar.showAbout()
            // From a previous project's menu, once it is open
            onExportRequested: function(zip) { exportDialog.openWith(zip) }
        }

        WindowEdges {
            anchors.fill: parent
            window: mainWindow
            visible: mainWindow.visibility !== Window.Maximized
        }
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

    StepImportDialog {
        id: stepImportDialog
        onImportRequested: function(file, options) { ReadSTL.read(workspaceArea.vtkViewport, file, options) }
        onConvertRequested: function(ids, options) {
            mainWindow.declinedConversion = ""
            MeshWorkflow.convertCad(ids, options)
        }
        onRejected: {
            if (converting && mainWindow.toolAfterConversion === "")
                mainWindow.declinedConversion = convertIds.join(",")
            mainWindow.toolAfterConversion = ""
        }
        onClosed: {
            if (!converting || MeshWorkflow.busy)
                return
            // Not converted: a tool's offer is forgotten; meshing's is not offered again for these
            if (mainWindow.toolAfterConversion !== "")
                mainWindow.toolAfterConversion = ""
            else if (ProjectManager.cadPendingConversion().length > 0)
                mainWindow.declinedConversion = convertIds.join(",")
        }
    }

    StlUnitDialog {
        id: stlUnitDialog
        onClosed: mainWindow.showPendingClosureNotice()
    }

    // Closing over changes since the project was opened or last saved by the user asks
    // first (most edits are saved at once, so Don't Save puts the project file back);
    // once answered, the window closes
    property bool closeAnswered: false
    onClosing: function(close) {
        if (closeAnswered || !ProjectManager.hasProject || !ProjectManager.hasChangesSinceSave)
            return
        close.accepted = false
        unsavedChangesDialog.open()
    }
    UnsavedChangesDialog {
        id: unsavedChangesDialog
        onSaveChosen: {
            // A failed save is shown by ErrorDialog, and the window stays
            if (!ProjectManager.saveChanges())
                return
            mainWindow.closeAnswered = true
            mainWindow.close()
        }
        onDiscardChosen: {
            // A failed write is shown by ErrorDialog, and the window stays
            if (!ProjectManager.discardChanges())
                return
            mainWindow.closeAnswered = true
            mainWindow.close()
        }
    }

    ConfirmDialog {
        id: undoDialog
        title: qsTr("Undo %1?").arg(History.undoLabel)
        message: History.undoWarning
        confirmText: qsTr("Undo")
        onAccepted: History.undo(true)
    }

    ExportDialog {
        id: exportDialog
    }

    Shortcut { sequence: "Ctrl+E"; enabled: ProjectManager.hasCase; onActivated: parametersDialog.open() }
    ParametersDialog {
        id: parametersDialog
        onSectionRequested: function(tab, tool, region, patch) {
            if (region !== "")
                PhysicsSetup.currentRegion = region
            if (patch !== "")
                chooseItem({ kind: "bcPatch", id: patch })
            else
                showTool(tab, tool)
        }
    }

    ConfirmDialog {
        id: methodSwitchDialog
        title: qsTr("Switch the meshing method?")
        confirmText: qsTr("Switch")
        onAccepted: mainWindow.switchMethod(mainWindow.pendingMethod)
    }

    OverwriteDialog {
        id: overwriteDialog
        // Meshing's dictionaries, or the solver's case
        property bool forSimulation: false
        onAccepted: forSimulation ? Simulation.confirmOverwrite() : MeshWorkflow.confirmOverwrite()
    }
    Connections {
        target: Simulation
        // The starting fields set: time 0 in Postprocessing, by phase with their interfaces
        function onInitialized() {
            Results.initialShown = true
            Results.refresh()
            ResultsSettings.time = "0"
            const view = PhysicsSetup.hasSolver ? PhysicsSetup.regionView() : ({})
            const fractions = (view.fields || []).filter(function(field) { return field.name.indexOf("alpha.") === 0 })
            // Each cell's main phase, and each phase's interface in its colour
            if (fractions.length > 0) {
                ResultsSettings.field = ":phases"
                ResultsSettings.interfacesOn = true
            }
            mainWindow.showTool("results", "fields")
        }
        function onOverwriteConfirmationRequired(file, change) {
            overwriteDialog.forSimulation = true
            overwriteDialog.file = file
            overwriteDialog.change = change
            overwriteDialog.open()
        }
        function onErrorOccurred(message) {
            errorDialog.text = message
            errorDialog.open()
        }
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
        function onExampleCreated(mesh) {
            mainWindow.exampleMeshing = mesh !== ""
        }
        function onProjectOpened() {
            mainWindow.exampleMeshing = false
            previewTimer.stop()
            welcomeScreen.visible = false
            mainWindow.chosenItem = ({})
            // After MeshWorkflow has read the project: the Geometry tab would bring
            // back what a snappy mesh hides
            Qt.callLater(function() {
                if (mainWindow.exampleMeshing)
                    mainWindow.showTool("mesh", "overview")
                else if (mainWindow.meshImported)
                    mainWindow.showTool("mesh", "import")
                else if (MeshWorkflow.hasMesh)
                    mainWindow.showTool("mesh", "quality")
                else
                    mainWindow.showTool("geometry", "surfaces")
            })
            propertiesPanel.hiddenByMesh = []
            propertiesPanel.hideOnArrival = []
            workspaceArea.vtkViewport.clearActors()
            mainWindow.showPatchGroups()
            for (const path of ProjectManager.geometryFiles())
                workspaceArea.vtkViewport.showProjectStl(path)
            workspaceArea.vtkViewport.setGeometryVisible(true)
            workspaceArea.vtkViewport.setMeshStyle("transparent")
            mainWindow.hideGeometryWithMesh = MeshWorkflow.hasMesh
            // After the project's own STLs, as any import is
            if (mainWindow.pendingGeometry !== "") {
                const path = mainWindow.pendingGeometry
                mainWindow.pendingGeometry = ""
                Qt.callLater(function() { mainWindow.importGeometryFile(path) })
            }
        }
    }

    // The report of an imported STL's surface, from MeshWorkflow.reportStlClosure
    property var pendingClosureNotice: null
    // An OBJ or STEP file that could not become an STL
    Connections {
        target: ReadSTL
        function onConversionFailed(message) {
            errorDialog.text = message
            errorDialog.open()
        }
    }
    // The section's layer stands in for the project's CAD and STLs while it shows
    Connections {
        target: FluidDomain
        function onActiveChanged() {
            workspaceArea.vtkViewport.setCadLayerVisible("project", !FluidDomain.active)
            // The project's STLs, the fluid's converted one among them, would cover the section's
            workspaceArea.vtkViewport.setGeometryHidden(FluidDomain.active)
        }
        function onErrorOccurred(message) {
            errorDialog.notify(qsTr("Fluid Domain"), message)
        }
    }

    function showPendingClosureNotice() {
        if (!pendingClosureNotice)
            return
        errorDialog.notify(pendingClosureNotice.heading, pendingClosureNotice.message)
        pendingClosureNotice = null
    }

    // A tab or input the new solver lacks goes back to choosing one
    Connections {
        target: PhysicsSetup
        function onSolverChanged() {
            Qt.callLater(function() {
                const tab = propertiesPanel.currentTab
                if (tab === "geometry" || tab === "mesh")
                    return
                const tool = (ribbon.tools[tab] || []).find(function(entry) { return entry.id === propertiesPanel.currentTool })
                if (!PhysicsSetup.hasSolver || (tool && !tool.enabled))
                    mainWindow.showTool("physics", "solver")
            })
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
            propertiesPanel.updateActorList(ids)
        }
        // A click on nothing clears the selection, and with it a patch chosen in the tree
        function onPartSelectionChanged() {
            // While a cfMesh patch is picked, a click in the view adds its patch
            if (MeshWorkflow.cfMeshPickTarget !== "" && workspaceArea.vtkViewport.selectedParts.length > 0) {
                const stl = workspaceArea.vtkViewport.selectedStl
                for (const part of workspaceArea.vtkViewport.selectedParts)
                    MeshWorkflow.pickCfMeshPart(stl, part)
                workspaceArea.vtkViewport.clearPartSelection()
                return
            }
            if (workspaceArea.vtkViewport.selectedParts.length === 0 && (mainWindow.chosenItem.kind === "patch" || mainWindow.chosenItem.kind === "part"))
                mainWindow.chosenItem = ({})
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
            ProjectManager.importGeometry(path)
            if (ProjectManager.hasProject) {
                const id = path.split("/").pop().replace(/\.[^.]*$/, "")
                // A STEP file says its units, and its STL is in metres already
                if (!ReadSTL.unitsKnown(path))
                    stlUnitDialog.start(id, mainWindow.stlBounds[id])
                MeshWorkflow.reportStlClosure(id)
            }
        }
        function onMeshLoaded(mesh) {
            mainWindow.meshInfo = mesh
            if (mainWindow.hideGeometryWithMesh) {
                // A background mesh is where the location in mesh is chosen, inside or
                // outside the geometry: both stay in sight, the mesh as lines, as in its preview
                const background = MeshWorkflow.shownMeshView === "block"
                                   || (MeshWorkflow.shownMeshView === "current" && MeshWorkflow.meshMethod === "blockMesh" && !mainWindow.meshImported)
                if (background) {
                    // Also those an earlier snappy or cfMesh mesh hid
                    propertiesPanel.showStlsHiddenByMesh()
                    workspaceArea.vtkViewport.setMeshStyle("wireframe")
                } else {
                    // Unticked in the tree, so its boxes say what is shown
                    propertiesPanel.hideStlsForMesh(ProjectManager.geometryFiles().map(function(path) {
                        return path.split("/").pop().replace(/\.[^.]*$/, "")
                    }))
                    workspaceArea.vtkViewport.setMeshStyle("shaded")
                }
            }
            mainWindow.hideGeometryWithMesh = false
            // The save that came with generating it happened before it appeared
            if (ProjectManager.hasProject)
                previewTimer.restart()
        }
        function onMeshUnloaded() {
            mainWindow.meshInfo = null
            // Nothing else shows what the settings apply to
            workspaceArea.vtkViewport.setGeometryVisible(true)
            propertiesPanel.showStlsHiddenByMesh()
        }
        function onMeshLoadFailed(message) {
            mainWindow.meshInfo = null
            errorDialog.text = message;
            errorDialog.open();
        }
    }

    Connections {
        target: MeshWorkflow
        function onDomainChanged() {
            // Before the preview, whose sides take their colours from these
            mainWindow.updatePatchTypes()
            workspaceArea.vtkViewport.setBlockPreview(MeshWorkflow.preview)
        }
        function onErrorOccurred(message) {
            errorDialog.text = message;
            errorDialog.open();
        }
        function onOverwriteConfirmationRequired(file, change) {
            overwriteDialog.forSimulation = false
            overwriteDialog.file = file;
            overwriteDialog.change = change;
            overwriteDialog.open();
        }
        function onMeshReady(caseDirectory) {
            mainWindow.updatePatchTypes()
            workspaceArea.vtkViewport.loadMesh(caseDirectory)
            // Feature edges of the geometry, not of this mesh
            workspaceArea.vtkViewport.clearFeatureEdges()
        }
        // The feature edges of each STL, once extracted
        function onFeatureEdgesReady(caseDirectory, vtmFiles) {
            workspaceArea.vtkViewport.showFeatureEdges(caseDirectory, vtmFiles)
        }
        // A finished check shows its report, from any Meshing section
        function onCheckReportChanged() {
            if (MeshWorkflow.checkReport.complete === true && mainWindow.exampleMeshing) {
                mainWindow.exampleMeshing = false
                mainWindow.showTool("run", "run")
            } else if (MeshWorkflow.checkReport.complete === true && propertiesPanel.currentTab === "mesh")
                mainWindow.showTool("mesh", "quality")
        }
        // An example whose mesh failed stays where the failure shows; one waiting for its
        // STLs to be read has not started yet
        function onAvailabilityChanged() {
            if (mainWindow.exampleMeshing && !MeshWorkflow.busy && !MeshWorkflow.exampleMeshWaiting)
                Qt.callLater(function() {
                    if (!MeshWorkflow.busy && !MeshWorkflow.exampleMeshWaiting && MeshWorkflow.checkReport.complete !== true)
                        mainWindow.exampleMeshing = false
                })
        }
        // Another method's sections go; an imported mesh's arrival or removal changes
        // which can open
        function onMeshingMethodChanged() {
            if (propertiesPanel.currentTab === "mesh" && mainWindow.meshTool(propertiesPanel.currentTool) !== propertiesPanel.currentTool)
                mainWindow.showTool("mesh", propertiesPanel.currentTool)
        }
        function onStlPatchesChanged() {
            mainWindow.showPatchGroups()
        }
        // Shown after the unit question, which is what came first, and only when the
        // surface has a problem: a closed one is reported in the Console alone
        function onStlClosureReported(id, message, closed) {
            if (closed)
                return
            mainWindow.pendingClosureNotice = { heading: qsTr("STL is not closed"), message: message }
            if (!stlUnitDialog.visible)
                mainWindow.showPendingClosureNotice()
        }
        function onStlEdited(path) {
            workspaceArea.vtkViewport.showProjectStl(path)
        }
        // The STLs made of the project's CAD, in the view in its place
        function onCadConverted(paths) {
            for (const path of paths)
                workspaceArea.vtkViewport.showProjectStl(path)
            // The tool that asked for it, on the STL it became
            const tool = mainWindow.toolAfterConversion
            mainWindow.toolAfterConversion = ""
            if (tool === "" || paths.length === 0)
                return
            const id = paths[0].substring(paths[0].lastIndexOf("/") + 1).replace(/\.stl$/i, "")
            mainWindow.chosenItem = { kind: "stl", id: id }
            mainWindow.showTool("geometry", tool === "create-patch" ? "surfaces" : tool)
        }
        // A part cut by a plane: an STL's shows; a CAD item's view follows the project
        function onGeometrySplit(id, stlPath) {
            if (stlPath !== "")
                workspaceArea.vtkViewport.showProjectStl(stlPath)
            if (id !== "")
                mainWindow.chosenItem = { kind: stlPath !== "" ? "stl" : "cad", id: id }
        }
        // Any new mesh stands in for the geometry, solid
        function onMeshGenerated() {
            mainWindow.hideGeometryWithMesh = true
        }
        function onMeshCleared() {
            workspaceArea.vtkViewport.clearMesh()
            workspaceArea.vtkViewport.setMeshStyle("transparent")
        }
    }

    // Undo the newest operation; one that deletes results asks first
    function undo() {
        if (!History.canUndo)
            return
        if (History.undoWarning !== "")
            undoDialog.open()
        else
            History.undo(false)
    }
    // The view shows the project's files as they are again, and the section of what was undone
    function reloadGeometry() {
        propertiesPanel.hiddenByMesh = []
        propertiesPanel.hideOnArrival = []
        workspaceArea.vtkViewport.clearActors()
        mainWindow.showPatchGroups()
        for (const path of ProjectManager.geometryFiles())
            workspaceArea.vtkViewport.showProjectStl(path)
        mainWindow.hideGeometryWithMesh = MeshWorkflow.hasMesh
    }

    Connections {
        target: History
        // After MeshWorkflow.reloadAfterUndo, which reloads or clears the mesh
        function onUndone(operation) {
            if (operation.tab === "geometry")
                mainWindow.reloadGeometry()
            if (operation.kind === "fluidDomain") {
                mainWindow.showStlTool("fluid-domain", operation.params.id)
            } else if (operation.tool !== "" && stlTools.indexOf(operation.tool) >= 0 && operation.params.id) {
                mainWindow.showStlTool(operation.tool, operation.params.id)
            } else if (operation.tab === "geometry" || operation.tab === "mesh") {
                mainWindow.showTool(operation.tab, operation.tool !== "" ? operation.tool : mainWindow.lastTools[operation.tab])
            }
        }
        function onErrorOccurred(message) {
            errorDialog.text = message
            errorDialog.open()
        }
        function onExported(directory) {
            exportDialog.close()
        }
    }
}
