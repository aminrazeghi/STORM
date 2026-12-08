import QtQuick
import QtQuick.Controls
import AppConfig
import MeshWorkflow
import "."

// An STL in the project tree: its row (eye, ⋮, ✕), then its patches or parts. Under a CAD
// item it is the STL that item became (by the item's recorded STL), one level further in.
Column {
    id: root

    required property string stlId
    required property bool stlVisible
    property var viewport: null
    property var chosen: ({})
    property string filter: ""
    property var objectMenu: null
    property int indent: 30
    property string badge: "STL"
    // What the row's tooltip adds: why it is under a CAD item
    property string note: ""
    signal itemChosen(var item)
    signal renameRequested(string newId)
    signal visibilitySet(bool shown)
    signal menuRequested(var button)
    signal removeRequested()
    signal patchMenuRequested(var patch, var button)

    readonly property string key: "stl:" + stlId
    readonly property bool matches: root.filter === "" || root.stlId.toLowerCase().indexOf(root.filter) >= 0
    // Whether the search leaves it in: its name or one of its rows matches
    readonly property bool wanted: root.matches || patchRows.anyMatch
    visible: wanted
    property bool open: true

    PatchTableRow {
        id: stlRow
        width: parent.width
        indent: root.indent
        badge: root.badge
        name: root.stlId
        swatch: MeshWorkflow.geometryColors[root.stlId] || "transparent"
        // Suppressed: left out of meshing
        italic: ProjectManager.suppressed.indexOf(root.stlId) >= 0
        active: root.chosen.kind === "stl" && root.chosen.id === root.stlId
        picked: root.viewport !== null && root.viewport.selectedObjects.indexOf(root.key) >= 0
        foldState: patchRows.parts.length + patchRows.patches.length > 0 ? (root.open || root.filter !== "" ? 1 : 0) : -1
        onFoldToggled: root.open = !root.open
        onTapped: {
            if (root.viewport)
                root.viewport.selectObjects([root.key])
            root.itemChosen({ kind: "stl", id: root.stlId })
        }
        onCtrlTapped: if (root.viewport) root.viewport.toggleObjectSelected(root.key)
        onContextRequested: function(x, y) {
            if (root.objectMenu)
                root.objectMenu.openFor(stlRow, x, y, [root.key], root.stlId, root.stlVisible, function(shown) { root.visibilitySet(shown) })
        }
        onRenamed: function(newName) { root.renameRequested(newName) }
        ToolTip.visible: root.note !== "" && hovered
        ToolTip.delay: 500
        ToolTip.text: root.note

        EyeToggle {
            shown: root.stlVisible
            what: qsTr("this STL")
            onSwitched: function(shown) { root.visibilitySet(shown) }
        }
        ToolButton {
            id: moreButton
            implicitWidth: 22
            implicitHeight: 22
            enabled: !MeshWorkflow.busy
            ToolTip.text: qsTr("More")
            ToolTip.visible: hovered
            ToolTip.delay: 400
            onClicked: root.menuRequested(moreButton)
            contentItem: Text { text: "⋮"; font.pixelSize: 14; color: Style.textColor; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
            background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
        }
        ToolButton {
            implicitWidth: 22
            implicitHeight: 22
            ToolTip.text: qsTr("Remove")
            ToolTip.visible: hovered
            ToolTip.delay: 400
            onClicked: root.removeRequested()
            contentItem: Text { text: "✕"; font.pixelSize: 11; color: Style.errorColor; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
            background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
        }
    }
    StlPatchRows {
        id: patchRows
        width: parent.width
        visible: root.open || root.filter !== ""
        stlId: root.stlId
        indent: root.indent + 20
        viewport: root.viewport
        chosen: root.chosen
        // The STL's own name matching shows all of it
        filter: root.matches ? "" : root.filter
        objectMenu: root.objectMenu
        onChosenPatch: function(patch) { root.itemChosen({ kind: "patch", stl: patch.stl, name: patch.name }) }
        onChosenPart: function(part) { root.itemChosen({ kind: "part", stl: root.stlId, name: part }) }
        onMenuRequested: function(patch, button) { root.patchMenuRequested(patch, button) }
    }
}
