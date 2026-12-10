import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import MeshWorkflow
import "."

// The Boundary Conditions tab: each patch's role and the condition of every field on
// it, and the fields' initial values
ColumnLayout {
    id: root

    // "patches" or "initial"
    property string tool: "patches"
    // The patch shown, chosen here or in the project tree
    property string patch: ""
    // From the project tree: what it chose, which a choice here then replaces
    property string treePatch: ""
    // The 3D view, and whether the tab shows, for the regions of Initial Conditions
    property var viewport: null
    property bool active: false
    // The mesh's [xMin, xMax, yMin, yMax, zMin, zMax], where a new region starts
    property var meshBounds: [0, 1, 0, 1, 0, 1]
    onTreePatchChanged: if (treePatch !== "") patch = treePatch

    property var view: ({})
    function refresh() { view = PhysicsSetup.hasSolver ? PhysicsSetup.regionView() : ({}) }
    Component.onCompleted: refresh()
    onVisibleChanged: if (visible) refresh()
    Connections {
        target: PhysicsSetup
        function onRegionChanged() { root.refresh() }
        function onSolverChanged() { root.refresh() }
    }
    readonly property var patches: view.patches || []
    readonly property var current: {
        for (const entry of patches) {
            if (entry.name === patch)
                return entry
        }
        return patches.length > 0 ? patches[0] : null
    }

    // The patch edited, highlighted in the view while Patches shows, so it is clear which
    readonly property string highlighted: active && tool === "patches" && current ? current.name : ""
    function updateHighlight() {
        if (viewport)
            viewport.setHighlightedPatch(PhysicsSetup.currentRegion, highlighted)
    }
    onHighlightedChanged: updateHighlight()
    onViewportChanged: updateHighlight()
    Connections {
        target: PhysicsSetup
        function onRegionChanged() { root.updateHighlight() }
    }

    spacing: 0

    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 0

            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: 10
                spacing: 8

                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "patches"
                    spacing: 8
                    Label {
                        Layout.fillWidth: true
                        visible: root.patches.length === 0
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: qsTr("The case has no patches yet: they come from the mesh. Generate or import one in the Meshing tab.")
                    }
                    // Every boundary, to choose one
                    Rectangle {
                        Layout.fillWidth: true
                        visible: root.patches.length > 0
                        implicitHeight: boundaryList.implicitHeight + 2
                        color: "transparent"
                        border.color: Style.handleColor
                        radius: 4
                        ColumnLayout {
                            id: boundaryList
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 1
                            spacing: 0
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 26
                                color: Style.panelAltColor
                                Text { anchors.verticalCenter: parent.verticalCenter; x: 8; text: qsTr("Boundaries"); color: Style.textColor; font.pixelSize: 11; font.bold: true }
                            }
                            Repeater {
                                model: root.patches
                                BoundaryRow {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    patch: modelData
                                    presets: root.view.presets || []
                                    roles: root.view.roles || []
                                    selected: root.current !== null && root.current.name === modelData.name
                                    onChosen: root.patch = modelData.name
                                    onRenamed: function(newName) {
                                        // A split mesh's patch is <region>/<patch>
                                        const split = PhysicsSetup.regions.length > 1
                                        const meshName = split ? PhysicsSetup.currentRegion + "/" + modelData.name : modelData.name
                                        // Chosen again once the list has the new name
                                        const shortName = newName.indexOf("/") >= 0 ? newName.split("/").pop() : newName
                                        // (the panel itself: this row is made again by then)
                                        const panel = root
                                        if (MeshWorkflow.renameMeshPatch(meshName, newName))
                                            Qt.callLater(function() { panel.patch = shortName })
                                    }
                                }
                            }
                        }
                    }
                    PatchEditor {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        visible: root.current !== null
                        patch: root.current || ({})
                        roles: root.view.roles || []
                        presets: root.view.presets || []
                        patchNames: root.patches.map(function(entry) { return entry.name })
                    }
                }

                InitialConditions {
                    Layout.fillWidth: true
                    visible: root.tool === "initial"
                    view: root.view
                    viewport: root.viewport
                    shown: root.active && root.tool === "initial"
                    meshBounds: root.meshBounds
                }

                IssueList { Layout.fillWidth: true; issues: root.view.issues || [] }
                CaseStatusLabel { Layout.fillWidth: true; visible: root.patches.length > 0 }
            }
        }
    }
}
