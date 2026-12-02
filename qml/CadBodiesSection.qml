import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// Some of a CAD item's bodies as a part of its own: a heat exchanger's tube bundle as a
// solid region, without its shell, bolts, and nuts. Ticked from the list (filtered by
// name), named, given a region, and merged into one body if they touch
ColumnLayout {
    id: root

    property string cadId: ""
    property var bodies: []
    property var chosen: ({})
    property bool open: false
    property string filter: ""
    property string partName: ""
    property string region: "solid"
    property bool merge: true
    property string status: ""

    readonly property var shown: bodies.filter(function(body) {
        return filter === "" || body.name.toLowerCase().indexOf(filter.toLowerCase()) >= 0
    })
    readonly property int chosenCount: Object.keys(chosen).length

    function choose(index, on) {
        const next = Object.assign({}, chosen)
        if (on)
            next[index] = true
        else
            delete next[index]
        chosen = next
    }
    function chooseShown(on) {
        const next = Object.assign({}, chosen)
        for (const body of shown) {
            if (on)
                next[body.index] = true
            else
                delete next[body.index]
        }
        chosen = next
    }

    onCadIdChanged: { bodies = []; chosen = ({}); open = false; filter = ""; status = ""; partName = cadId + "_bodies" }
    Layout.fillWidth: true
    spacing: 4

    Connections {
        target: MeshWorkflow
        function onCadBodiesListed(id, list) { if (id === root.cadId) root.bodies = list }
        function onCadBodiesAdded(name) {
            root.status = name === "" ? "" : qsTr("%1 is in the project; %2 is no longer meshed.").arg(name).arg(root.cadId)
            if (name !== "")
                root.chosen = ({})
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
        TextSettingRow {
            Layout.fillWidth: true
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
            enabled: root.chosenCount > 0 && root.partName !== "" && !MeshWorkflow.busy
            text: qsTr("Add %n Body(ies) as %1", "", root.chosenCount).arg(root.partName)
            onClicked: MeshWorkflow.addCadBodies(root.cadId, Object.keys(root.chosen).map(Number), root.partName, root.region,
                                                 root.merge)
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
