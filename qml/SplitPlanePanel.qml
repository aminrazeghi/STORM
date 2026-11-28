import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import CadGeometry
import MeshWorkflow
import SplitPlane
import "."

// Geometry's Split by Plane section: an STL or CAD item cut by a plane, for a model that is
// symmetric about it. The plane shows in the view with arrows to drag; its numbers are here.
// The side the blue arrow points to is kept, the cut closed by a symmetry patch, and the
// whole suppressed for the part.
ColumnLayout {
    id: root

    property bool active: false
    // The item chosen in the tree, {kind, id}: what the section opens on
    property var chosen: ({})
    // STL bounds by id, in metres, as the view reports them
    property var stlBounds: ({})
    property var stlIds: []
    property string capName: "symmetry"

    // Every STL and CAD item: {id, kind, label}
    readonly property var targets: {
        const list = []
        for (const item of ProjectManager.cadItems)
            list.push({ id: item.id, kind: "cad", label: item.id + (item.kind === "fluid" ? qsTr("  (fluid, STEP)") : qsTr("  (STEP)")) })
        for (const id of stlIds)
            list.push({ id: id, kind: "stl", label: id + qsTr("  (STL)") })
        return list
    }
    readonly property int targetIndex: targets.findIndex(function(t) { return t.id === SplitPlane.target && t.kind === SplitPlane.targetKind })
    readonly property bool ready: targetIndex >= 0 && !MeshWorkflow.busy

    function boundsOf(id, kind) {
        return kind === "cad" ? CadGeometry.bounds(id) : (stlBounds[id] || [])
    }
    // The item chosen in the tree, or the first there is
    // One asked for before the view has it (a split's half), chosen when it arrives
    property var wanted: null
    function choose(id, kind) {
        const found = targets.find(function(t) { return t.id === id && (!kind || t.kind === kind) })
        wanted = found || !id ? null : { id: id, kind: kind }
        const pick = found || (targetIndex >= 0 ? targets[targetIndex] : targets[0])
        if (pick)
            SplitPlane.setTarget(pick.id, pick.kind, boundsOf(pick.id, pick.kind))
    }
    function split() {
        MeshWorkflow.splitGeometry(SplitPlane.target, SplitPlane.targetKind, SplitPlane.origin, SplitPlane.normal, capName)
    }

    onActiveChanged: {
        SplitPlane.active = active
        if (active && (chosen.kind === "stl" || chosen.kind === "cad"))
            choose(chosen.id, chosen.kind)
        else if (active && targetIndex < 0)
            choose("")
    }
    onTargetsChanged: {
        if (wanted && targets.some(function(t) { return t.id === wanted.id && t.kind === wanted.kind }))
            choose(wanted.id, wanted.kind)
        else if (active && targetIndex < 0)
            choose("")
        // A new list resets the box's index
        Qt.callLater(function() { targetBox.currentIndex = root.targetIndex })
    }
    onTargetIndexChanged: targetBox.currentIndex = targetIndex
    // A CAD item read after the section opened, or an STL's bounds arriving
    Connections {
        target: CadGeometry
        function onLoadingChanged() {
            if (root.active && SplitPlane.targetKind === "cad")
                SplitPlane.setTarget(SplitPlane.target, "cad", root.boundsOf(SplitPlane.target, "cad"))
        }
    }

    spacing: 6

    SectionTitle { title: qsTr("Geometry") }
    ComboBox {
        id: targetBox
        Layout.fillWidth: true
        implicitHeight: 28
        font.pixelSize: 11
        enabled: root.targets.length > 0
        model: root.targets.map(function(t) { return t.label })
        Component.onCompleted: currentIndex = root.targetIndex
        onActivated: function(index) { root.choose(root.targets[index].id, root.targets[index].kind) }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: root.targets.length === 0
              ? qsTr("No geometry yet. Import an STL or STEP file to begin.")
              : qsTr("For a model symmetric about a plane: half of it is kept and meshed, and the cut becomes a symmetry patch. A STEP file is cut exactly; a fluid domain keeps its ports.")
    }

    SectionTitle { title: qsTr("Plane"); Layout.topMargin: 6 }
    VectorSettingRow {
        Layout.fillWidth: true
        label: qsTr("Point (m)")
        hint: qsTr("A point the plane passes through")
        value: SplitPlane.origin
        onEdited: function(v) { for (let k = 0; k < 3; ++k) SplitPlane.setOrigin(k, v[k]) }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        label: qsTr("Normal")
        hint: qsTr("At right angles to the plane, pointing to the side kept")
        value: SplitPlane.normal.map(function(c) { return Number(Number(c).toFixed(4)) })
        onEdited: function(v) { SplitPlane.setNormal(v) }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        Label { text: qsTr("Normal along"); font.pixelSize: 11; color: Style.textColor; Layout.fillWidth: true }
        Repeater {
            model: ["X", "Y", "Z"]
            AppButton {
                required property int index
                required property string modelData
                implicitHeight: 24
                implicitWidth: 34
                text: modelData
                onClicked: SplitPlane.alignNormal(index)
            }
        }
        AppButton { implicitHeight: 24; text: qsTr("Flip"); onClicked: SplitPlane.flip() }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        Label { text: qsTr("Rotate about"); font.pixelSize: 11; color: Style.textColor; Layout.fillWidth: true }
        ComboBox {
            id: rotateAxis
            implicitHeight: 26
            Layout.preferredWidth: 50
            font.pixelSize: 11
            model: ["X", "Y", "Z"]
        }
        NumberField {
            id: rotateDegrees
            Layout.preferredWidth: 46
            value: 90
            ToolTip.text: qsTr("Degrees")
            ToolTip.visible: hovered
            ToolTip.delay: 500
        }
        Label { text: "°"; font.pixelSize: 11; color: Style.textColor }
        AppButton { implicitHeight: 24; text: qsTr("Rotate"); onClicked: SplitPlane.rotate(rotateAxis.currentIndex, rotateDegrees.value) }
    }
    AppButton {
        Layout.fillWidth: true
        implicitHeight: 26
        text: qsTr("Through the Middle")
        enabled: root.targetIndex >= 0
        onClicked: SplitPlane.centre()
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("In the view: the blue arrow moves the plane along its normal and points to the side kept; the light blue ones move it across (these three at a corner of the plane); the orange ones at its edges tilt it, a degree at a time. Moves land on %1 m.")
              .arg(Number(SplitPlane.step.toPrecision(3)))
    }

    SectionTitle { title: qsTr("Cut"); Layout.topMargin: 6 }
    TextSettingRow {
        Layout.fillWidth: true
        label: qsTr("Patch name")
        hint: qsTr("The patch the cut becomes, of type symmetry")
        value: root.capName
        onEdited: function(text) { root.capName = text.trim() === "" ? "symmetry" : text.trim() }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Splitting adds the half as %1_half and suppresses %1; undo takes it back. A STEP part becomes STL in the Meshing tab.")
              .arg(SplitPlane.target || qsTr("the item"))
    }
}
