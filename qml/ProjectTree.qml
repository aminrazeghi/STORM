import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import CadGeometry
import History
import MeshWorkflow
import "."

// What the project holds. Choosing something shows its settings in the right panel.
FloatingPanel {
    id: root

    required property var actorModel
    property var viewport: null
    property var meshInfo: null
    // {patch name: type}, for the mesh's patches
    property var patchTypes: ({})
    // { kind: "stl" | "patch" | "part" | "mesh", ... } of what was chosen
    property var chosen: ({})
    signal itemChosen(var item)
    // Whether the Run tab's monitor graphs show, which the Monitors row's eye switches
    property bool graphsShown: true
    signal graphsToggled()
    signal renameStlRequested(string id, string newId)
    signal renamePatchRequested(var patch)
    signal stlSectionRequested(string tool, string id)

    function openStlEdit(kind, id) { stlMenu.startEdit(kind, id) }
    function setStlVisible(id, visible) { stlMenu.setVisibleById(id, visible) }

    property bool geometryOpen: true
    property bool meshOpen: true
    // The search over the tree's names, lower case
    readonly property string filter: searchField.text.trim().toLowerCase()
    // STL ids a CAD item became, listed under that item instead
    readonly property var cadStls: {
        const claimed = {}
        for (const item of ProjectManager.cadItems)
            if (item.stl)
                claimed[item.stl] = true
        return claimed
    }
    function removeStl(id) {
        ProjectManager.removeGeometry(id)
        if (root.viewport)
            root.viewport.removeActor(id)
    }
    // Which of the shown mesh's patches are hidden
    property var hiddenPatches: ({})
    onMeshInfoChanged: hiddenPatches = ({})
    // Interfaces the view draws as their other side (the same faces), by name
    property var coveredPatches: ({})
    Connections {
        target: root.viewport
        function onCoveredPatchesChanged(patches) {
            const covered = {}
            for (const name of patches)
                covered[name] = true
            root.coveredPatches = covered
        }
    }
    // One patch's eye draws an interface's side instead of the other's; many at once
    // (a region, the whole mesh) keep the usual side
    function setPatchesShown(names, shown) {
        const prefer = names.length === 1
        const copy = Object.assign({}, root.hiddenPatches)
        for (const name of names) {
            copy[name] = !shown
            if (root.viewport)
                root.viewport.setMeshPatchVisible(name, shown, prefer)
        }
        root.hiddenPatches = copy
    }

    StlMenu {
        id: stlMenu
        actorModel: root.actorModel
        viewport: root.viewport
        onSectionRequested: function(tool, id) { root.stlSectionRequested(tool, id) }
    }
    CadMenu {
        id: cadMenu
        onSectionRequested: function(tool, id) { root.stlSectionRequested(tool, id) }
    }
    SceneObjectMenu {
        id: sceneObjectMenu
        viewport: root.viewport
        // Both edit the part's STEP file, and Undo brings it back
        onDeleteBodiesRequested: function(id, indices) { MeshWorkflow.removeCadBodies(id, indices) }
        onCombineBodiesRequested: function(id, indices) { MeshWorkflow.combineCadBodies(id, indices) }
    }
    // A part's bodies edited, or that undone, are numbered anew: what was selected of them is
    // not what it was
    function forgetBodiesOf(id) {
        if (!root.viewport)
            return
        const prefix = "body:" + id + "/"
        root.viewport.selectObjects(root.viewport.selectedObjects.filter(function(key) { return key.indexOf(prefix) !== 0 }))
    }
    Connections {
        target: MeshWorkflow
        function onCadBodiesEdited(id, message) { if (message !== "") root.forgetBodiesOf(id) }
    }
    Connections {
        target: History
        function onUndone(operation) { if (operation.kind === "editCadBodies") root.forgetBodiesOf(operation.params.id) }
    }
    StlPatchMenu {
        id: patchMenu
        viewport: root.viewport
        onRenameRequested: function(patch) { root.renamePatchRequested(patch) }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            Text { text: qsTr("PROJECT"); color: Style.white; font.bold: true; font.pixelSize: 11; Layout.fillWidth: true }
            TitleBarButton {
                implicitHeight: 24
                implicitWidth: 26
                enabled: ProjectManager.hasProject
                icon.source: "../icons/app-open.svg"
                tip: qsTr("Open the project's folder")
                onClicked: Qt.openUrlExternally(ProjectManager.folderUrl())
            }
            TitleBarButton {
                implicitHeight: 24
                implicitWidth: 26
                enabled: ProjectManager.hasProject
                icon.source: "../icons/app-terminal.svg"
                tip: qsTr("Open a terminal in the project's folder, with OpenFOAM loaded")
                onClicked: ProjectManager.openTerminal("", ConfigManager.activeOpenFoamPath)
            }
            TitleBarButton {
                implicitHeight: 24
                implicitWidth: 26
                enabled: ProjectManager.hasProject
                icon.source: "../icons/project-settings.svg"
                tip: qsTr("Project settings: how its meshes, fields, and times are written")
                onClicked: projectSettings.open()
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }
        Text {
            Layout.fillWidth: true
            text: ProjectManager.hasProject ? ProjectManager.projectName : qsTr("No project")
            color: Style.accentText
            font.bold: true
            font.pixelSize: 12
            elide: Text.ElideRight
        }

        TextField {
            id: searchField
            Layout.fillWidth: true
            implicitHeight: 28
            visible: ProjectManager.hasProject
            placeholderText: qsTr("Filter by name…")
            font.pixelSize: 11
            selectByMouse: true
            rightPadding: clearSearch.visible ? 24 : 6
            Keys.onEscapePressed: text = ""
            ToolButton {
                id: clearSearch
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: searchField.text !== ""
                implicitWidth: 22
                implicitHeight: 22
                onClicked: searchField.text = ""
                contentItem: Text { text: "✕"; font.pixelSize: 10; color: Style.mutedText; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: 2

                TreeHeader {
                    Layout.fillWidth: true
                    label: qsTr("Geometry")
                    summary: root.actorModel.count === 0 && ProjectManager.cadItems.length === 0 ? qsTr("Nothing imported")
                             : ProjectManager.cadItems.length === 0 ? qsTr("%n STL(s)", "", root.actorModel.count)
                             : qsTr("%n CAD, ", "", ProjectManager.cadItems.length) + qsTr("%n STL(s)", "", root.actorModel.count)
                    iconSource: "../icons/view-solid.svg"
                    expanded: root.geometryOpen
                    selected: root.chosen.kind === "geometry"
                    onToggled: root.geometryOpen = !root.geometryOpen
                    onTapped: root.itemChosen({ kind: "geometry" })

                    // All of it at once, each item's own eye kept for when it shows again
                    EyeToggle {
                        visible: root.viewport !== null && (root.actorModel.count > 0 || ProjectManager.cadItems.length > 0)
                        shown: root.viewport !== null && root.viewport.geometryVisible
                        what: qsTr("all the geometry")
                        onSwitched: function(shown) { root.viewport.setGeometryVisible(shown) }
                    }
                }
                // STEP parts and fluid domains, kept as CAD, each with the STL it became
                Column {
                    Layout.fillWidth: true
                    visible: root.geometryOpen || root.filter !== ""
                    Repeater {
                        model: ProjectManager.cadItems
                        CadTreeEntry {
                            required property var modelData
                            width: parent.width
                            item: modelData
                            actorModel: root.actorModel
                            viewport: root.viewport
                            chosen: root.chosen
                            filter: root.filter
                            objectMenu: sceneObjectMenu
                            onItemChosen: function(item) { root.itemChosen(item) }
                            onMenuRequested: function(item, button) { cadMenu.openFor(item, button) }
                            onStlVisibilitySet: function(id, shown) { root.setStlVisible(id, shown) }
                            onStlMenuRequested: function(index, button) { stlMenu.openFor(index, button) }
                            onStlRenameRequested: function(id, newId) { root.renameStlRequested(id, newId) }
                            onStlRemoveRequested: function(id) { root.removeStl(id) }
                            onPatchMenuRequested: function(patch, button) { patchMenu.openFor(patch, button) }
                        }
                    }
                }
                // STLs no CAD item became
                Column {
                    Layout.fillWidth: true
                    visible: root.geometryOpen || root.filter !== ""
                    Repeater {
                        model: root.actorModel
                        StlTreeEntry {
                            id: stlEntry
                            required property int index
                            required property var model
                            width: parent.width
                            stlId: model.actorId
                            stlVisible: model.visible
                            visible: wanted && !root.cadStls[model.actorId]
                            viewport: root.viewport
                            chosen: root.chosen
                            filter: root.filter
                            objectMenu: sceneObjectMenu
                            onItemChosen: function(item) { root.itemChosen(item) }
                            onRenameRequested: function(newId) { root.renameStlRequested(stlEntry.model.actorId, newId) }
                            onVisibilitySet: function(shown) { root.setStlVisible(stlEntry.model.actorId, shown) }
                            onMenuRequested: function(button) { stlMenu.openFor(stlEntry.index, button) }
                            onRemoveRequested: root.removeStl(stlEntry.model.actorId)
                            onPatchMenuRequested: function(patch, button) { patchMenu.openFor(patch, button) }
                        }
                    }
                }

                TreeHeader {
                    Layout.fillWidth: true
                    label: qsTr("Mesh")
                    summary: root.meshInfo ? qsTr("%1 cells").arg(Number(root.meshInfo.cells).toLocaleString(Qt.locale(), "f", 0))
                                           : MeshWorkflow.hasMesh ? qsTr("Not shown") : qsTr("Not generated")
                    iconSource: "../icons/tool-cells.svg"
                    expanded: root.meshOpen
                    expandable: root.meshInfo !== null
                    selected: root.chosen.kind === "mesh"
                    onToggled: root.meshOpen = !root.meshOpen
                    onTapped: root.itemChosen({ kind: "mesh" })

                    // Every patch at once: a background mesh's sides crowd the location's point
                    EyeToggle {
                        visible: root.meshInfo !== null && root.meshInfo.patches.length > 0
                        shown: {
                            const patches = root.meshInfo ? root.meshInfo.patches : []
                            for (let i = 0; i < patches.length; ++i)
                                if (!root.hiddenPatches[patches[i].name])
                                    return true
                            return false
                        }
                        what: qsTr("the mesh's patches")
                        onSwitched: function(shown) {
                            root.setPatchesShown(root.meshInfo.patches.map(function(patch) { return patch.name }), shown)
                        }
                    }
                }
                MeshPatchRows {
                    Layout.fillWidth: true
                    visible: root.meshOpen || root.filter !== ""
                    patches: root.meshInfo ? root.meshInfo.patches : []
                    patchTypes: root.patchTypes
                    hiddenPatches: root.hiddenPatches
                    coveredPatches: root.coveredPatches
                    viewport: root.viewport
                    filter: root.filter
                    objectMenu: sceneObjectMenu
                    onChosen: root.itemChosen({ kind: "mesh" })
                    onVisibilityChanged: function(names, shown) { root.setPatchesShown(names, shown) }
                }

                ParameterTreeRows {
                    Layout.fillWidth: true
                    chosen: root.chosen
                    onItemChosen: function(item) { root.itemChosen(item) }
                }
                PhysicsTreeRows {
                    Layout.fillWidth: true
                    chosen: root.chosen
                    graphsShown: root.graphsShown
                    onGraphsToggled: root.graphsToggled()
                    onItemChosen: function(item) { root.itemChosen(item) }
                }
                PostTreeRows {
                    Layout.fillWidth: true
                    chosen: root.chosen
                    onItemChosen: function(item) { root.itemChosen(item) }
                }
            }
        }
    }

    ProjectSettingsDialog { id: projectSettings }
}
