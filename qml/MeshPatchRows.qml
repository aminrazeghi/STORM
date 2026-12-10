import QtQuick
import QtQuick.Controls

import AppConfig
import MeshWorkflow

// The mesh's patches under the Mesh row of the project tree. A split mesh (patches named
// <region>/<patch>) lists each region with its eye, colour, and faces, its patches under it
Column {
    id: root

    required property var patches        // [{name, faces}] as the view loaded them
    property var patchTypes: ({})
    property var hiddenPatches: ({})
    property var coveredPatches: ({})    // interfaces drawn as their other side
    property var viewport: null
    // The tree's search, lower case
    property string filter: ""
    property var objectMenu: null
    signal visibilityChanged(var names, bool shown)
    signal chosen()

    // Regions in the order meshed, then any other, each with its patches
    readonly property var groups: {
        const byRegion = {}
        const order = []
        for (const region of MeshWorkflow.meshRegions)
            order.push(region.name)
        let plain = []
        for (const patch of patches) {
            const slash = patch.name.indexOf("/")
            if (slash <= 0) {
                plain.push(patch)
                continue
            }
            const region = patch.name.slice(0, slash)
            if (!byRegion[region]) {
                byRegion[region] = []
                if (order.indexOf(region) < 0)
                    order.push(region)
            }
            byRegion[region].push({ name: patch.name, short: patch.name.slice(slash + 1), faces: patch.faces })
        }
        const list = []
        for (const region of order)
            if (byRegion[region])
                list.push({ region: region, patches: byRegion[region] })
        return { regions: list, plain: plain }
    }
    property var folded: ({})

    function regionColor(name) {
        for (const region of MeshWorkflow.meshRegions)
            if (region.name === name)
                return region.color
        return Style.mutedText
    }
    function matches(name) { return root.filter === "" || name.toLowerCase().indexOf(root.filter) >= 0 }
    function picked(key) { return root.viewport !== null && root.viewport.selectedObjects.indexOf(key) >= 0 }
    function select(key) { if (root.viewport) root.viewport.selectObjects([key]) }
    function toggle(key) { if (root.viewport) root.viewport.toggleObjectSelected(key) }
    function faceText(count) {
        return Number(count).toLocaleString(Qt.locale(), "f", 0)
    }

    // A mesh of one region: its patches as before
    Repeater {
        model: root.groups.plain
        PatchTableRow {
            id: plainRow
            required property var modelData
            width: root.width
            visible: root.matches(modelData.name)
            indent: 30
            badge: "FOAM"
            readonly property string key: "patch:" + modelData.name
            picked: root.picked(key)
            onCtrlTapped: root.toggle(plainRow.key)
            onContextRequested: function(x, y) {
                if (root.objectMenu)
                    root.objectMenu.openFor(plainRow, x, y, [plainRow.key], plainRow.modelData.name, !root.hiddenPatches[plainRow.modelData.name],
                                            function(shown) { root.visibilityChanged([plainRow.modelData.name], shown) })
            }
            swatch: Style.patchColor(root.patchTypes[modelData.name])
            // In the case's mesh only: generating again brings back the names it is made with
            editable: !MeshWorkflow.busy
            onRenamed: function(newName) { MeshWorkflow.renameMeshPatch(plainRow.modelData.name, newName) }
            name: modelData.name
            onTapped: {
                root.select(plainRow.key)
                root.chosen()
            }

            Text { text: root.faceText(plainRow.modelData.faces); color: Style.mutedText; font.pixelSize: 9 }
            EyeToggle {
                shown: !root.hiddenPatches[plainRow.modelData.name]
                what: qsTr("this patch")
                onSwitched: function(shown) { root.visibilityChanged([plainRow.modelData.name], shown) }
            }
        }
    }

    // A split mesh: each region, then its patches
    Repeater {
        model: root.groups.regions
        Column {
            id: regionGroup
            required property var modelData
            width: root.width
            readonly property bool regionMatch: root.matches(modelData.region)
            readonly property bool anyMatch: regionMatch || modelData.patches.some(function(patch) { return root.matches(patch.short) })
            visible: anyMatch
            readonly property bool open: !root.folded[modelData.region] || (root.filter !== "" && !regionMatch)
            readonly property var names: modelData.patches.map(function(patch) { return patch.name })
            readonly property string key: "region:" + modelData.region

            PatchTableRow {
                id: regionRow
                width: parent.width
                indent: 30
                badge: "REGION"
                name: regionGroup.modelData.region
                editable: false
                swatch: root.regionColor(regionGroup.modelData.region)
                picked: root.picked(regionGroup.key)
                foldState: regionGroup.open ? 1 : 0
                onFoldToggled: {
                    const copy = Object.assign({}, root.folded)
                    copy[regionGroup.modelData.region] = regionGroup.open
                    root.folded = copy
                }
                onTapped: {
                    root.select(regionGroup.key)
                    root.chosen()
                }
                onCtrlTapped: root.toggle(regionGroup.key)
                onContextRequested: function(x, y) {
                    if (root.objectMenu)
                        root.objectMenu.openFor(regionRow, x, y, [regionGroup.key], regionGroup.modelData.region, regionEye.shown,
                                                function(shown) { root.visibilityChanged(regionGroup.names, shown) })
                }

                Text {
                    text: {
                        let total = 0
                        for (const patch of regionGroup.modelData.patches)
                            total += patch.faces
                        return root.faceText(total)
                    }
                    color: Style.mutedText
                    font.pixelSize: 9
                }
                EyeToggle {
                    id: regionEye
                    shown: {
                        for (const name of regionGroup.names)
                            if (!root.hiddenPatches[name])
                                return true
                        return false
                    }
                    what: qsTr("the region %1").arg(regionGroup.modelData.region)
                    onSwitched: function(shown) { root.visibilityChanged(regionGroup.names, shown) }
                }
            }
            Repeater {
                model: regionGroup.open ? regionGroup.modelData.patches : []
                PatchTableRow {
                    id: patchRow
                    required property var modelData
                    width: regionGroup.width
                    visible: regionGroup.regionMatch || root.matches(modelData.short)
                    indent: 50
                    badge: "FOAM"
                    name: modelData.short
                    // Renamed in its region's mesh; an interface's sides name each other, so keep theirs
                    editable: !MeshWorkflow.busy && modelData.short.indexOf("_to_") < 0
                    onRenamed: function(newName) { MeshWorkflow.renameMeshPatch(patchRow.modelData.name, newName) }
                    swatch: Style.patchColor(root.patchTypes[modelData.name])
                    readonly property string key: "patch:" + modelData.name
                    picked: root.picked(key)
                    onTapped: {
                        root.select(patchRow.key)
                        root.chosen()
                    }
                    onCtrlTapped: root.toggle(patchRow.key)
                    onContextRequested: function(x, y) {
                        if (root.objectMenu)
                            root.objectMenu.openFor(patchRow, x, y, [patchRow.key], patchRow.modelData.name, !root.hiddenPatches[patchRow.modelData.name],
                                                    function(shown) { root.visibilityChanged([patchRow.modelData.name], shown) })
                    }
                    ToolTip.visible: hovered && root.coveredPatches[modelData.name] === true
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("The same faces as the other region's side, which is drawn instead. Turn this eye on to draw this side.")

                    Text { text: root.faceText(patchRow.modelData.faces); color: Style.mutedText; font.pixelSize: 9 }
                    EyeToggle {
                        // An interface drawn as its other side shows crossed: its eye draws this side
                        shown: !root.hiddenPatches[patchRow.modelData.name] && !root.coveredPatches[patchRow.modelData.name]
                        what: qsTr("this patch")
                        onSwitched: function(shown) { root.visibilityChanged([patchRow.modelData.name], shown) }
                    }
                }
            }
        }
    }
}
