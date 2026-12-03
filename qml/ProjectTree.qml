import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import CadGeometry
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
    // Which of the shown mesh's patches are hidden
    property var hiddenPatches: ({})
    onMeshInfoChanged: hiddenPatches = ({})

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
                }
                // STEP parts and fluid domains, kept as CAD
                Column {
                    Layout.fillWidth: true
                    visible: root.geometryOpen
                    Repeater {
                        model: ProjectManager.cadItems
                        PatchTableRow {
                            id: cadRow
                            required property var modelData
                            width: parent.width
                            indent: 30
                            name: modelData.id
                            badge: modelData.kind === "fluid" ? "FLUID" : "STEP"
                            swatch: MeshWorkflow.geometryColors[modelData.id] || "transparent"
                            italic: !modelData.meshed
                            editable: false
                            active: root.chosen.kind === "cad" && root.chosen.id === modelData.id
                            onTapped: root.itemChosen({ kind: "cad", id: cadRow.modelData.id })

                            EyeToggle {
                                shown: !CadGeometry.hidden[cadRow.modelData.id]
                                what: qsTr("this CAD")
                                onSwitched: function(shown) { CadGeometry.setItemVisible(cadRow.modelData.id, shown) }
                            }
                            ToolButton {
                                id: cadMore
                                implicitWidth: 22
                                implicitHeight: 22
                                ToolTip.text: qsTr("More")
                                ToolTip.visible: hovered
                                ToolTip.delay: 400
                                onClicked: cadMenu.openFor(cadRow.modelData, cadMore)
                                contentItem: Text { text: "⋮"; font.pixelSize: 14; color: Style.textColor; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
                            }
                        }
                    }
                }
                Column {
                    Layout.fillWidth: true
                    visible: root.geometryOpen
                    Repeater {
                        model: root.actorModel
                        Column {
                            id: stlEntry
                            required property int index
                            required property var model
                            width: parent.width

                            PatchTableRow {
                                width: parent.width
                                indent: 30
                                name: stlEntry.model.actorId
                                swatch: MeshWorkflow.geometryColors[stlEntry.model.actorId] || "transparent"
                                // Suppressed: left out of meshing
                                italic: ProjectManager.suppressed.indexOf(stlEntry.model.actorId) >= 0
                                active: root.chosen.kind === "stl" && root.chosen.id === stlEntry.model.actorId
                                onTapped: root.itemChosen({ kind: "stl", id: stlEntry.model.actorId })
                                onRenamed: function(newName) { root.renameStlRequested(stlEntry.model.actorId, newName) }

                                EyeToggle {
                                    shown: stlEntry.model.visible
                                    what: qsTr("this STL")
                                    onSwitched: function(shown) { root.setStlVisible(stlEntry.model.actorId, shown) }
                                }
                                ToolButton {
                                    id: moreButton
                                    implicitWidth: 22
                                    implicitHeight: 22
                                    enabled: !MeshWorkflow.busy
                                    ToolTip.text: qsTr("More")
                                    ToolTip.visible: hovered
                                    ToolTip.delay: 400
                                    onClicked: stlMenu.openFor(stlEntry.index, moreButton)
                                    contentItem: Text { text: "⋮"; font.pixelSize: 14; color: Style.textColor; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                    background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
                                }
                                ToolButton {
                                    implicitWidth: 22
                                    implicitHeight: 22
                                    ToolTip.text: qsTr("Remove")
                                    ToolTip.visible: hovered
                                    ToolTip.delay: 400
                                    onClicked: {
                                        const id = stlEntry.model.actorId
                                        ProjectManager.removeGeometry(id)
                                        if (root.viewport)
                                            root.viewport.removeActor(id)
                                    }
                                    contentItem: Text { text: "✕"; font.pixelSize: 11; color: Style.errorColor; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                    background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
                                }
                            }
                            StlPatchRows {
                                width: parent.width
                                stlId: stlEntry.model.actorId
                                viewport: root.viewport
                                chosen: root.chosen
                                onChosenPatch: function(patch) { root.itemChosen({ kind: "patch", stl: patch.stl, name: patch.name }) }
                                onChosenPart: function(part) { root.itemChosen({ kind: "part", stl: stlEntry.model.actorId, name: part }) }
                                onMenuRequested: function(patch, button) { patchMenu.openFor(patch, button) }
                            }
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
                            const copy = Object.assign({}, root.hiddenPatches)
                            for (const patch of root.meshInfo.patches) {
                                copy[patch.name] = !shown
                                if (root.viewport)
                                    root.viewport.setMeshPatchVisible(patch.name, shown)
                            }
                            root.hiddenPatches = copy
                        }
                    }
                }
                Column {
                    Layout.fillWidth: true
                    visible: root.meshOpen
                    Repeater {
                        model: root.meshInfo ? root.meshInfo.patches : []
                        PatchTableRow {
                            id: meshRow
                            required property var modelData
                            width: parent.width
                            indent: 30
                            badge: "FOAM"
                            swatch: Style.patchColor(root.patchTypes[modelData.name])
                            // In the case's mesh only: generating again brings back the names it is made with
                            editable: !MeshWorkflow.busy
                            onRenamed: function(newName) { MeshWorkflow.renameMeshPatch(meshRow.modelData.name, newName) }
                            name: modelData.name
                            onTapped: root.itemChosen({ kind: "mesh" })

                            Text {
                                text: meshRow.modelData.faces
                                color: Style.mutedText
                                font.pixelSize: 9
                            }
                            EyeToggle {
                                shown: !root.hiddenPatches[meshRow.modelData.name]
                                what: qsTr("this patch")
                                onSwitched: function(shown) {
                                    const copy = Object.assign({}, root.hiddenPatches)
                                    copy[meshRow.modelData.name] = !shown
                                    root.hiddenPatches = copy
                                    if (root.viewport)
                                        root.viewport.setMeshPatchVisible(meshRow.modelData.name, shown)
                                }
                            }
                        }
                    }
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
