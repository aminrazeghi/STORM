import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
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
    // { kind: "stl" | "patch" | "domain" | "side" | "mesh", ... } of what was chosen
    property var chosen: ({})
    signal itemChosen(var item)
    signal importRequested()
    signal renameStlRequested(string id, string newId)
    signal renamePatchRequested(var patch)
    signal stlSectionRequested(string tool, string id)

    function openStlEdit(kind, id) { stlMenu.startEdit(kind, id) }
    function setStlVisible(id, visible) { stlMenu.setVisibleById(id, visible) }

    property bool geometryOpen: true
    property bool domainOpen: false
    property bool meshOpen: true
    // Which of the shown mesh's patches are hidden
    property var hiddenPatches: ({})
    onMeshInfoChanged: hiddenPatches = ({})
    readonly property var domain: MeshWorkflow.domain

    StlMenu {
        id: stlMenu
        actorModel: root.actorModel
        viewport: root.viewport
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
                icon.source: "../icons/tool-import.svg"
                tip: qsTr("Import STL")
                onClicked: root.importRequested()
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
                    summary: root.actorModel.count === 0 ? qsTr("Nothing imported") : qsTr("%n STL(s)", "", root.actorModel.count)
                    iconSource: "../icons/view-solid.svg"
                    expanded: root.geometryOpen
                    selected: root.chosen.kind === "geometry"
                    onToggled: root.geometryOpen = !root.geometryOpen
                    onTapped: root.itemChosen({ kind: "geometry" })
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
                                indent: 10
                                name: stlEntry.model.actorId
                                active: root.chosen.kind === "stl" && root.chosen.id === stlEntry.model.actorId
                                onTapped: root.itemChosen({ kind: "stl", id: stlEntry.model.actorId })
                                onRenamed: function(newName) { root.renameStlRequested(stlEntry.model.actorId, newName) }

                                AppCheckBox {
                                    implicitWidth: 18
                                    checked: stlEntry.model.visible
                                    ToolTip.text: checked ? qsTr("Hide") : qsTr("Show")
                                    ToolTip.visible: hovered
                                    ToolTip.delay: 400
                                    onToggled: root.setStlVisible(stlEntry.model.actorId, checked)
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
                                onMenuRequested: function(patch, button) { patchMenu.openFor(patch, button) }
                            }
                        }
                    }
                }

                TreeHeader {
                    Layout.fillWidth: true
                    label: qsTr("Background Mesh")
                    summary: {
                        const d = root.domain
                        return d.min === undefined ? qsTr("No domain yet")
                                                   : qsTr("%1 × %2 × %3 cells").arg(d.cells[0]).arg(d.cells[1]).arg(d.cells[2])
                    }
                    iconSource: "../icons/tool-domain.svg"
                    expanded: root.domainOpen
                    expandable: root.domain.min !== undefined
                    selected: root.chosen.kind === "domain"
                    onToggled: root.domainOpen = !root.domainOpen
                    onTapped: root.itemChosen({ kind: "domain" })
                }
                Column {
                    Layout.fillWidth: true
                    visible: root.domainOpen && root.domain.patches !== undefined
                    Repeater {
                        model: {
                            // Sides with one name are one patch
                            const seen = []
                            for (const name of root.domain.patches || []) {
                                if (seen.indexOf(name) < 0)
                                    seen.push(name)
                            }
                            return seen
                        }
                        PatchTableRow {
                            required property string modelData
                            width: parent.width
                            indent: 10
                            badge: "BOX"
                            swatch: Style.patchColor(MeshWorkflow.stlPatchType(modelData))
                            name: modelData
                            active: root.chosen.kind === "side" && root.chosen.name === modelData
                            onTapped: root.itemChosen({ kind: "side", name: modelData })
                            onRenamed: function(newName) { MeshWorkflow.renameBlockPatch(modelData, newName) }
                        }
                    }
                }

                TreeHeader {
                    Layout.fillWidth: true
                    label: qsTr("Mesh")
                    summary: root.meshInfo ? qsTr("%1 cells").arg(root.meshInfo.cells)
                                           : MeshWorkflow.hasMesh ? qsTr("Not shown") : qsTr("Not generated")
                    iconSource: "../icons/tool-cells.svg"
                    expanded: root.meshOpen
                    expandable: root.meshInfo !== null
                    selected: root.chosen.kind === "mesh"
                    onToggled: root.meshOpen = !root.meshOpen
                    onTapped: root.itemChosen({ kind: "mesh" })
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
                            indent: 10
                            badge: "FOAM"
                            swatch: Style.patchColor(root.patchTypes[modelData.name])
                            editable: false
                            name: modelData.name
                            onTapped: root.itemChosen({ kind: "mesh" })

                            Text {
                                text: meshRow.modelData.faces
                                color: Style.mutedText
                                font.pixelSize: 9
                            }
                            AppCheckBox {
                                implicitWidth: 18
                                checked: !root.hiddenPatches[meshRow.modelData.name]
                                ToolTip.text: qsTr("Show this patch")
                                ToolTip.visible: hovered
                                ToolTip.delay: 400
                                onToggled: {
                                    root.hiddenPatches[meshRow.modelData.name] = !checked
                                    if (root.viewport)
                                        root.viewport.setMeshPatchVisible(meshRow.modelData.name, checked)
                                }
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 48
            visible: ProjectManager.hasCase
            color: Style.panelAltColor
            radius: 4
            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 8
                anchors.verticalCenter: parent.verticalCenter
                spacing: 3
                Text { text: qsTr("CASE DIRECTORY"); color: Style.mutedText; font.pixelSize: 9 }
                Text {
                    width: parent.width
                    text: ProjectManager.caseDirectory
                    color: Style.textColor
                    font.family: "monospace"
                    font.pixelSize: 10
                    elide: Text.ElideMiddle
                    HoverHandler { id: pathHover }
                    ToolTip.text: text
                    ToolTip.visible: pathHover.hovered
                    ToolTip.delay: 500
                }
            }
        }
    }
}
