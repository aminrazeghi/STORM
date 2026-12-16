import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The patches of one STL, under its row in the project tree, or its parts while it has
// none: double-clicking either renames it. Each has an eye (its parts in the view), and
// right-click offers the view's selection, focus, isolation, and X-ray.
Column {
    id: root

    required property string stlId
    property var viewport: null
    property var chosen: ({})
    // The tree's search, lower case; empty shows every row
    property string filter: ""
    property var objectMenu: null
    property int indent: 50
    signal chosenPatch(var patch)
    signal chosenPart(string part)
    signal menuRequested(var patch, var button)

    readonly property var patches: MeshWorkflow.stlPatches.filter(function(patch) { return patch.stl === root.stlId })
    // A file with no names (every binary one) has one part, with none to change
    readonly property var parts: {
        const parts = MeshWorkflow.stlParts[root.stlId] || []
        return patches.length > 0 || (parts.length === 1 && parts[0] === "whole") ? [] : parts
    }
    // Whether any row matches the search
    readonly property bool anyMatch: {
        if (root.filter === "")
            return true
        for (const part of root.parts)
            if (part.toLowerCase().indexOf(root.filter) >= 0)
                return true
        for (const patch of root.patches)
            if (patch.name.toLowerCase().indexOf(root.filter) >= 0)
                return true
        return false
    }

    function partKey(part) { return "part:" + root.stlId + "/" + part }
    function partShown(part) {
        return !root.viewport || !root.viewport.hiddenParts[root.stlId + "/" + part]
    }
    function partPicked(part) {
        if (!root.viewport)
            return false
        return root.viewport.selectedObjects.indexOf(partKey(part)) >= 0
               || (root.viewport.selectedStl === root.stlId && root.viewport.selectedParts.indexOf(part) >= 0)
    }
    // Ctrl+click while the view holds surfaces of this STL for a patch (the Geometry
    // tab): the row's surfaces join that selection, or leave it if all are in it, so
    // several patches can become one. Returns false where there is no such selection.
    function toggleInPartSelection(parts) {
        if (!root.viewport || root.viewport.selectedStl !== root.stlId || parts.length === 0)
            return false
        const selected = root.viewport.selectedParts.slice()
        const all = parts.every(function(part) { return selected.indexOf(part) >= 0 })
        const next = all ? selected.filter(function(part) { return parts.indexOf(part) < 0 })
                         : selected.concat(parts.filter(function(part) { return selected.indexOf(part) < 0 }))
        root.viewport.selectParts(root.stlId, next)
        return true
    }
    function matches(name) { return root.filter === "" || name.toLowerCase().indexOf(root.filter) >= 0 }

    Repeater {
        model: root.parts

        PatchTableRow {
            id: partRow
            required property string modelData
            width: root.width
            visible: root.matches(modelData)
            name: modelData
            badge: "PART"
            indent: root.indent
            editable: !MeshWorkflow.busy
            active: root.chosen.kind === "part" && root.chosen.stl === root.stlId && root.chosen.name === modelData
            picked: root.partPicked(modelData)
            onRenamed: function(newName) { MeshWorkflow.renameStlPart(root.stlId, modelData, newName) }
            onTapped: {
                if (root.viewport) {
                    root.viewport.clearObjectSelection()
                    root.viewport.selectParts(root.stlId, [modelData])
                }
                root.chosenPart(modelData)
            }
            onCtrlTapped: {
                if (root.viewport && !root.toggleInPartSelection([modelData]))
                    root.viewport.toggleObjectSelected(root.partKey(modelData))
            }
            onContextRequested: function(x, y) {
                if (root.objectMenu)
                    root.objectMenu.openFor(partRow, x, y, [root.partKey(partRow.modelData)], partRow.modelData, root.partShown(partRow.modelData),
                                            function(shown) { root.viewport.setPartsVisible(root.stlId, [partRow.modelData], shown) })
            }

            EyeToggle {
                shown: root.partShown(partRow.modelData)
                what: qsTr("this part")
                onSwitched: function(shown) { if (root.viewport) root.viewport.setPartsVisible(root.stlId, [partRow.modelData], shown) }
            }
        }
    }

    Repeater {
        model: root.patches

        PatchTableRow {
            id: row
            required property var modelData
            width: root.width
            visible: root.matches(modelData.name)
            name: modelData.name
            badge: "PATCH"
            italic: modelData.rest
            swatch: Style.patchColor(modelData.type)
            indent: root.indent
            active: root.chosen.kind === "patch" && root.chosen.stl === modelData.stl && root.chosen.name === modelData.name
            // Picked while every part of it is
            picked: {
                if (!root.viewport || row.modelData.parts.length === 0)
                    return false
                for (const part of row.modelData.parts)
                    if (!root.partPicked(part))
                        return false
                return true
            }
            readonly property bool shown: {
                for (const part of row.modelData.parts)
                    if (root.partShown(part))
                        return true
                return false
            }
            onRenamed: function(newName) { MeshWorkflow.renameStlPatch(row.modelData.stl, row.modelData.name, newName) }

            onTapped: {
                if (root.viewport) {
                    root.viewport.clearObjectSelection()
                    root.viewport.selectParts(row.modelData.stl, row.modelData.parts)
                }
                root.chosenPatch(row.modelData)
            }
            // Its parts, as objects: added together, or taken out together
            readonly property var keys: row.modelData.parts.map(root.partKey)
            onCtrlTapped: {
                if (!root.viewport || root.toggleInPartSelection(row.modelData.parts))
                    return
                const keys = row.keys
                const selected = root.viewport.selectedObjects.slice()
                const all = keys.every(function(key) { return selected.indexOf(key) >= 0 })
                const next = all ? selected.filter(function(key) { return keys.indexOf(key) < 0 })
                                 : selected.concat(keys.filter(function(key) { return selected.indexOf(key) < 0 }))
                root.viewport.selectObjects(next)
            }
            onContextRequested: function(x, y) {
                if (root.objectMenu && row.modelData.parts.length > 0)
                    root.objectMenu.openFor(row, x, y, row.keys, row.modelData.name, row.shown,
                                            function(shown) { root.viewport.setPartsVisible(root.stlId, row.modelData.parts, shown) })
            }

            Text {
                text: row.modelData.type
                font.pixelSize: 9
                color: Style.mutedText
            }
            EyeToggle {
                shown: row.shown
                what: qsTr("this patch")
                onSwitched: function(shown) { if (root.viewport) root.viewport.setPartsVisible(root.stlId, row.modelData.parts, shown) }
            }
            ToolButton {
                id: moreButton
                implicitWidth: 22
                implicitHeight: 22
                enabled: !MeshWorkflow.busy
                ToolTip.text: qsTr("Rename, set the type, or delete")
                ToolTip.visible: hovered
                ToolTip.delay: 400
                onClicked: root.menuRequested(row.modelData, moreButton)
                contentItem: Text {
                    text: "⋮"
                    font.pixelSize: 14
                    color: Style.textColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 4
                    color: parent.hovered ? Style.hoverColor : "transparent"
                }
            }
        }
    }
}
