import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import CadGeometry
import MeshWorkflow
import "."

// Some of a CAD item's bodies as a part of its own: a heat exchanger's tube bundle as a
// solid region, without its shell, bolts, and nuts. Ticked from the list (filtered by
// name), named, given a region, and merged into one body if they touch; or each body a part
// of its own under its name in the CAD, for an assembly of many parts. Or the ticked bodies
// deleted from the part's STEP file (bolts), or combined into one there.
//
// The ticks are the view's selection of the part's bodies (body:<id>/<index>, the same
// indices): ticking one paints it in the view, and bodies selected in the tree or the view
// (Shift+click a range there) are ticked. While the list is open, a part its eye hid is
// shown, and hidden again once it closes.
ColumnLayout {
    id: root

    property string cadId: ""
    property var viewport: null
    // Whether the view draws its STL in its place, so bodies cannot be shown
    property bool drawnAsStl: false
    property var bodies: []
    // Ticks without a view
    property var localChosen: ({})
    property bool open: false
    property string filter: ""
    property string partName: ""
    property string region: "solid"
    property bool merge: true
    // Each body a part of its own, named as in the CAD, rather than one part named here
    property bool apart: false
    property string status: ""
    // The part was hidden, and the list showed it
    property string shownByList: ""

    readonly property string prefix: "body:" + cadId + "/"
    // {index: true} of each body ticked
    readonly property var chosen: {
        if (!viewport)
            return localChosen
        const map = {}
        for (const key of viewport.selectedObjects)
            if (key.indexOf(prefix) === 0)
                map[Number(key.substring(prefix.length))] = true
        return map
    }
    readonly property var shown: bodies.filter(function(body) {
        return filter === "" || body.name.toLowerCase().indexOf(filter.toLowerCase()) >= 0
    })
    readonly property int chosenCount: Object.keys(chosen).length
    readonly property var chosenIndices: Object.keys(chosen).map(Number).sort(function(a, b) { return a - b })

    // The ticks as they are to be: the view's selection, less this part's bodies, plus them
    function setChosen(next) {
        if (!viewport) {
            localChosen = next
            return
        }
        const keys = viewport.selectedObjects.filter(function(key) { return key.indexOf(prefix) !== 0 })
        for (const index of Object.keys(next))
            keys.push(prefix + index)
        viewport.selectObjects(keys)
    }
    function choose(index, on) {
        const next = Object.assign({}, chosen)
        if (on)
            next[index] = true
        else
            delete next[index]
        setChosen(next)
    }
    function chooseShown(on) {
        const next = Object.assign({}, chosen)
        for (const body of shown) {
            if (on)
                next[body.index] = true
            else
                delete next[body.index]
        }
        setChosen(next)
    }
    // Shows the part while the list is open, if its eye hid it; hides it again after
    function showWhileOpen(on) {
        if (on && cadId !== "" && CadGeometry.hidden[cadId]) {
            shownByList = cadId
            CadGeometry.setItemVisible(cadId, true)
        } else if (!on && shownByList !== "") {
            CadGeometry.setItemVisible(shownByList, false)
            shownByList = ""
        }
    }
    // Read again where the file changed (edited, or that undone); an unchanged file's list
    // comes back at once
    function relist() {
        if (open && cadId !== "")
            MeshWorkflow.listCadBodies(cadId)
    }

    onOpenChanged: showWhileOpen(open)
    Component.onDestruction: showWhileOpen(false)
    onCadIdChanged: { showWhileOpen(false); bodies = []; localChosen = ({}); open = false; filter = ""; status = ""; partName = cadId + "_bodies" }
    Layout.fillWidth: true
    spacing: 4

    Connections {
        target: ProjectManager
        function onCadChanged() { root.relist() }
    }
    Connections {
        target: MeshWorkflow
        function onCadBodiesListed(id, list) { if (id === root.cadId) root.bodies = list }
        function onCadBodiesAddedApart(names) {
            root.status = names.length === 0 ? ""
                        : qsTr("%1 parts in the project, named as in the CAD; %2 is no longer meshed.").arg(names.length).arg(root.cadId)
            if (names.length > 0)
                root.setChosen({})
        }
        function onCadBodiesAdded(name) {
            root.status = name === "" ? "" : qsTr("%1 is in the project; %2 is no longer meshed.").arg(name).arg(root.cadId)
            if (name !== "")
                root.setChosen({})
        }
        function onCadBodiesEdited(id, message) {
            if (id !== root.cadId)
                return
            root.status = message
        }
    }

    AppButton {
        Layout.fillWidth: true
        text: root.open ? qsTr("Hide Bodies") : qsTr("Bodies as a Part…")
        enabled: root.cadId !== ""
        onClicked: {
            root.open = !root.open
            if (root.open && root.bodies.length === 0)
                MeshWorkflow.listCadBodies(root.cadId)
        }
        ToolTip.text: qsTr("Choose some of its bodies, such as a tube bundle, and add them as a part of their own, a solid or a fluid region")
        ToolTip.visible: hovered
        ToolTip.delay: 500
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.open
        spacing: 4
        Label {
            Layout.fillWidth: true
            visible: root.bodies.length === 0
            font.pixelSize: 11
            color: Style.mutedText
            text: qsTr("Reading its bodies…")
        }
        TextField {
            Layout.fillWidth: true
            visible: root.bodies.length > 0
            placeholderText: qsTr("Filter by name")
            text: root.filter
            onTextEdited: root.filter = text
        }
        RowLayout {
            visible: root.bodies.length > 0
            spacing: 4
            AppButton { text: qsTr("Tick Shown"); onClicked: root.chooseShown(true) }
            AppButton { text: qsTr("Untick Shown"); onClicked: root.chooseShown(false) }
            Label { text: qsTr("%1 of %2").arg(root.chosenCount).arg(root.bodies.length); font.pixelSize: 11; color: Style.textColor }
        }
        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(220, contentHeight)
            visible: root.bodies.length > 0
            clip: true
            model: root.shown
            delegate: AppCheckBox {
                required property var modelData
                width: ListView.view.width
                text: modelData.name + "  ·  " + Number(modelData.volume * 1e6).toPrecision(4) + " cm³"
                checked: root.chosen[modelData.index] === true
                onToggled: root.choose(modelData.index, checked)
            }
            ScrollBar.vertical: ScrollBar {}
        }
        Label {
            Layout.fillWidth: true
            visible: root.bodies.length > 0
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.mutedText
            text: root.drawnAsStl ? qsTr("The view draws the STL it became, so ticked bodies are not shown there. Shift+click in the project tree selects a range of its bodies, which ticks them here.")
                                  : qsTr("Ticked bodies are selected in the view. Shift+click in the project tree selects a range of them, Ctrl+click one more.")
        }
        RowLayout {
            Layout.fillWidth: true
            visible: root.bodies.length > 0
            spacing: 4
            AppButton {
                Layout.fillWidth: true
                text: qsTr("Delete Ticked")
                enabled: root.chosenCount > 0 && root.chosenCount < root.bodies.length && !MeshWorkflow.busy
                onClicked: MeshWorkflow.removeCadBodies(root.cadId, root.chosenIndices)
                ToolTip.text: qsTr("Removes them from %1's STEP file, such as bolts and nuts the simulation does not need. Undo brings them back.").arg(root.cadId)
                ToolTip.visible: hovered
                ToolTip.delay: 500
            }
            AppButton {
                Layout.fillWidth: true
                text: qsTr("Combine Ticked")
                enabled: root.chosenCount >= 2 && !MeshWorkflow.busy
                onClicked: MeshWorkflow.combineCadBodies(root.cadId, root.chosenIndices)
                ToolTip.text: qsTr("Replaces them in %1's STEP file by one body, their union, without the faces between those that touch. Undo separates them again.").arg(root.cadId)
                ToolTip.visible: hovered
                ToolTip.delay: 500
            }
        }
        Label { text: qsTr("Add as"); font.pixelSize: 11; color: Style.textColor }
        UnitButtonRow {
            Layout.fillWidth: true
            units: [{ id: "one", label: qsTr("One part") }, { id: "apart", label: qsTr("A part each") }]
            current: root.apart ? "apart" : "one"
            onChosen: function(id) { root.apart = id === "apart" }
        }
        Label {
            Layout.fillWidth: true
            visible: root.apart
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.mutedText
            text: qsTr("Each ticked body becomes a part of its own, named as in the CAD (spaces and other characters OpenFOAM cannot read become _, and a name the project has already gets a number).")
        }
        TextSettingRow {
            Layout.fillWidth: true
            visible: !root.apart
            label: qsTr("Name")
            hint: qsTr("The new part's name, and its region's")
            value: root.partName
            onEdited: function(text) { root.partName = text }
        }
        Label { text: qsTr("Region"); font.pixelSize: 11; color: Style.textColor }
        UnitButtonRow {
            Layout.fillWidth: true
            units: [{ id: "", label: qsTr("None") }, { id: "fluid", label: qsTr("Fluid") }, { id: "solid", label: qsTr("Solid") }]
            current: root.region
            onChosen: function(id) { root.region = id }
        }
        AppCheckBox {
            visible: !root.apart
            text: qsTr("Merge into one body")
            checked: root.merge
            onToggled: root.merge = checked
            ToolTip.text: qsTr("Their union, without the faces between touching bodies: tubes and the rods filling some of them conduct as one solid")
            ToolTip.visible: hovered
            ToolTip.delay: 500
        }
        AppButton {
            Layout.fillWidth: true
            primary: true
            enabled: root.chosenCount > 0 && (root.apart || root.partName !== "") && !MeshWorkflow.busy
            text: root.apart ? (root.chosenCount === 1 ? qsTr("Add 1 Body as a Part") : qsTr("Add %1 Bodies as Parts").arg(root.chosenCount))
                             : root.chosenCount === 1 ? qsTr("Add 1 Body as %1").arg(root.partName)
                                                      : qsTr("Add %1 Bodies as %2").arg(root.chosenCount).arg(root.partName)
            onClicked: {
                const indices = root.chosenIndices
                if (root.apart)
                    MeshWorkflow.addCadBodiesApart(root.cadId, indices, root.region)
                else
                    MeshWorkflow.addCadBodies(root.cadId, indices, root.partName, root.region, root.merge)
            }
        }
    }
    Label {
        Layout.fillWidth: true
        visible: root.status !== ""
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.successColor
        text: root.status
    }
}
