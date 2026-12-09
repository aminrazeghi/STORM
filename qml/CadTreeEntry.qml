import QtQuick
import QtQuick.Controls
import AppConfig
import CadGeometry
import MeshWorkflow
import "."

// A CAD item in the project tree: its row, then either its components (the STEP file's
// bodies, each with an eye, while the CAD is what the view draws) or, once converted, the
// STL it became, which the view draws in its place. Which is drawn is said on the row,
// and the row's eye acts on that one. The STL is found by the id the project recorded at
// conversion, never by a name that looks alike.
Column {
    id: root

    required property var item          // ProjectManager.cadItems' entry
    required property var actorModel
    property var viewport: null
    property var chosen: ({})
    property string filter: ""
    property var objectMenu: null
    signal itemChosen(var item)
    signal menuRequested(var item, var button)
    signal stlVisibilitySet(string id, bool shown)
    signal stlMenuRequested(int index, var button)
    signal stlRenameRequested(string id, string newId)
    signal stlRemoveRequested(string id)
    signal patchMenuRequested(var patch, var button)

    readonly property string key: "cad:" + item.id
    // The STL it became, while the project lists it
    readonly property int stlIndex: {
        if (!item.stl)
            return -1
        for (let i = 0; i < actorModel.count; ++i)
            if (actorModel.get(i).actorId === item.stl)
                return i
        return -1
    }
    readonly property bool hasStl: stlIndex >= 0
    // The view draws the STL once it is up to date, the CAD otherwise
    readonly property bool stlStandsIn: hasStl && item.converted
    readonly property bool stlShown: hasStl && actorModel.count > 0 && actorModel.get(stlIndex) !== undefined
                                     && actorModel.get(stlIndex).visible
    readonly property bool cadShown: !CadGeometry.hidden[item.id]
    // The file's bodies, once read
    readonly property var components: {
        CadGeometry.modelsRead
        return CadGeometry.components(item.id)
    }
    function componentLabel(body) {
        return body.name !== "" ? body.name : qsTr("Body %1").arg(body.index + 1)
    }
    function bodyKey(index) { return "body:" + root.item.id + "/" + index }
    function bodyShown(index) { return !CadGeometry.hiddenBodies[root.item.id + "/" + index] }
    function matches(name) { return root.filter === "" || name.toLowerCase().indexOf(root.filter) >= 0 }
    // The body last clicked, where Shift+click's range starts
    property int anchor: -1
    // This file's bodies in the view's selection, by index
    function selectedBodies() {
        if (!root.viewport)
            return []
        const prefix = "body:" + root.item.id + "/"
        return root.viewport.selectedObjects.filter(function(key) { return key.indexOf(prefix) === 0 })
                   .map(function(key) { return Number(key.substring(prefix.length)) })
                   .sort(function(a, b) { return a - b })
    }
    // The bodies listed from the anchor to index (those the filter shows), selected; adding
    // keeps the selection there was
    function selectRange(index, adding) {
        if (!root.viewport)
            return
        const from = root.anchor >= 0 ? root.anchor : index
        const low = Math.min(from, index), high = Math.max(from, index)
        const keys = root.components.filter(function(body) {
            return body.index >= low && body.index <= high && (root.filter === "" || root.ownMatch || root.matches(root.componentLabel(body)))
        }).map(function(body) { return root.bodyKey(body.index) })
        if (adding) {
            const selected = root.viewport.selectedObjects.slice()
            root.viewport.selectObjects(selected.concat(keys.filter(function(key) { return selected.indexOf(key) < 0 })))
        } else {
            root.viewport.selectObjects(keys)
        }
        if (root.anchor < 0)
            root.anchor = index
    }

    readonly property bool ownMatch: matches(item.id)
    readonly property bool componentMatch: {
        if (root.filter === "" || root.stlStandsIn)
            return false
        for (const body of root.components)
            if (matches(componentLabel(body)))
                return true
        return false
    }
    visible: ownMatch || componentMatch || (stlLoader.item !== null && stlLoader.item.wanted)
    property bool open: false

    PatchTableRow {
        id: cadRow
        width: parent.width
        indent: 30
        name: root.item.id
        badge: root.item.kind === "fluid" ? "FLUID" : "STEP"
        swatch: MeshWorkflow.geometryColors[root.item.id] || "transparent"
        italic: !root.item.meshed
        editable: false
        active: root.chosen.kind === "cad" && root.chosen.id === root.item.id
        picked: root.viewport !== null && (root.viewport.selectedObjects.indexOf(root.key) >= 0
                                           || (root.stlStandsIn && root.viewport.selectedObjects.indexOf("stl:" + root.item.stl) >= 0))
        foldState: root.stlStandsIn || root.hasStl || root.components.length > 1 ? (root.open || root.filter !== "" ? 1 : 0) : -1
        onFoldToggled: root.open = !root.open
        // What the view draws of it
        readonly property var drawnKeys: [root.stlStandsIn ? "stl:" + root.item.stl : root.key]
        onTapped: {
            if (root.viewport)
                root.viewport.selectObjects(cadRow.drawnKeys)
            root.itemChosen({ kind: "cad", id: root.item.id })
        }
        onCtrlTapped: if (root.viewport) root.viewport.toggleObjectSelected(cadRow.drawnKeys[0])
        onContextRequested: function(x, y) {
            if (root.objectMenu)
                root.objectMenu.openFor(cadRow, x, y, cadRow.drawnKeys, root.item.id, eye.shown, function(shown) { eye.switched(shown) })
        }
        ToolTip.visible: hovered
        ToolTip.delay: 500
        ToolTip.text: root.stlStandsIn ? qsTr("Drawn as the STL it became, %1, listed under it. Its eye shows or hides that STL.").arg(root.item.stl)
                      : root.hasStl ? qsTr("Drawn as CAD: the STL it became, %1, is older than the CAD and listed under it.").arg(root.item.stl)
                      : qsTr("Drawn as CAD. Its components (the file's bodies) are listed under it.")

        Text {
            text: root.stlStandsIn ? qsTr("as STL") : qsTr("as CAD")
            color: Style.mutedText
            font.pixelSize: 9
        }
        EyeToggle {
            id: eye
            shown: root.stlStandsIn ? root.stlShown : root.cadShown
            what: root.stlStandsIn ? qsTr("its STL") : qsTr("this CAD")
            onSwitched: function(shown) {
                if (root.stlStandsIn)
                    root.stlVisibilitySet(root.item.stl, shown)
                else
                    CadGeometry.setItemVisible(root.item.id, shown)
            }
        }
        ToolButton {
            id: cadMore
            implicitWidth: 22
            implicitHeight: 22
            ToolTip.text: qsTr("More")
            ToolTip.visible: hovered
            ToolTip.delay: 400
            onClicked: root.menuRequested(root.item, cadMore)
            contentItem: Text { text: "⋮"; font.pixelSize: 14; color: Style.textColor; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
            background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
        }
    }

    // The bodies, while the CAD is what is drawn; a file of one body has nothing to list
    Column {
        width: parent.width
        visible: !root.stlStandsIn && root.components.length > 1 && (root.open || root.componentMatch)
        Repeater {
            model: parent.visible ? root.components : []
            PatchTableRow {
                id: bodyRow
                required property var modelData
                width: root.width
                visible: root.ownMatch && root.filter !== "" ? true : root.matches(root.componentLabel(modelData))
                indent: 50
                badge: "BODY"
                name: root.componentLabel(modelData)
                editable: false
                rangeSelectable: true
                readonly property string key: root.bodyKey(modelData.index)
                picked: root.viewport !== null && root.viewport.selectedObjects.indexOf(key) >= 0
                onTapped: {
                    root.anchor = modelData.index
                    if (root.viewport) root.viewport.selectObjects([bodyRow.key])
                }
                onCtrlTapped: {
                    root.anchor = modelData.index
                    if (root.viewport) root.viewport.toggleObjectSelected(bodyRow.key)
                }
                onShiftTapped: function(adding) { root.selectRange(modelData.index, adding) }
                onContextRequested: function(x, y) {
                    if (!root.objectMenu)
                        return
                    // On a selected body, the menu acts on this file's bodies selected
                    const selected = root.selectedBodies()
                    const indices = selected.indexOf(modelData.index) >= 0 ? selected : [modelData.index]
                    const keys = indices.map(function(index) { return root.bodyKey(index) })
                    const label = indices.length === 1 ? bodyRow.name : qsTr("%1 Bodies").arg(indices.length)
                    const shown = indices.every(function(index) { return root.bodyShown(index) })
                    root.objectMenu.openFor(bodyRow, x, y, keys, label, shown,
                                            function(show) {
                                                for (const index of indices)
                                                    CadGeometry.setBodyVisible(root.item.id, index, show)
                                            },
                                            { id: root.item.id, indices: indices, editable: root.item.kind === "part" })
                }

                EyeToggle {
                    shown: root.bodyShown(bodyRow.modelData.index)
                    what: qsTr("this component")
                    onSwitched: function(shown) { CadGeometry.setBodyVisible(root.item.id, bodyRow.modelData.index, shown) }
                }
            }
        }
    }

    // The STL it became
    Loader {
        id: stlLoader
        width: parent.width
        active: root.hasStl
        visible: active && item !== null && item.wanted && (root.open || root.filter !== "")
        sourceComponent: StlTreeEntry {
            stlId: root.item.stl
            stlVisible: root.stlShown
            viewport: root.viewport
            chosen: root.chosen
            filter: root.ownMatch ? "" : root.filter
            objectMenu: root.objectMenu
            indent: 50
            note: root.stlStandsIn ? qsTr("Made from %1 when it was converted, and drawn in its place").arg(root.item.id)
                                   : qsTr("Made from %1, but older than it: the CAD is drawn until it is converted again").arg(root.item.id)
            onItemChosen: function(item) { root.itemChosen(item) }
            onRenameRequested: function(newId) { root.stlRenameRequested(root.item.stl, newId) }
            onVisibilitySet: function(shown) { root.stlVisibilitySet(root.item.stl, shown) }
            onMenuRequested: function(button) { root.stlMenuRequested(root.stlIndex, button) }
            onRemoveRequested: root.stlRemoveRequested(root.item.stl)
            onPatchMenuRequested: function(patch, button) { root.patchMenuRequested(patch, button) }
        }
    }
}
