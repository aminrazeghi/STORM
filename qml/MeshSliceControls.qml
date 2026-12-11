import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// Mesh Quality's Slice: a plane across x, y, or z through the mesh's cells, each cell it
// crosses drawn as a polygon with its edges, so the cell sizes, refinement, and layers
// inside the mesh show on one surface (VtkViewport::showMeshSlice). Shown while the
// section shows and the box is ticked, for the session; dragging the slider cuts again.
ColumnLayout {
    id: root

    property var viewport: null
    // The section shows
    property bool active: false

    property bool sliced: false
    property int axis: 2
    property real fraction: 0.5
    // What the view reported: {error, cells, at, min, max}
    property var shown: ({})

    readonly property bool drawing: active && sliced && MeshWorkflow.hasMesh && ProjectManager.hasCase
    function update() {
        if (!viewport)
            return
        if (drawing)
            viewport.showMeshSlice(ProjectManager.caseDirectory, axis, fraction)
        else
            viewport.clearMeshSlice()
    }
    onDrawingChanged: update()
    onAxisChanged: update()
    onFractionChanged: update()
    Connections {
        target: MeshWorkflow
        // A new mesh, or the same reloaded: cut it again
        function onMeshReady() { if (root.drawing) root.update() }
    }
    Connections {
        target: root.viewport
        function onMeshSliceShown(info) { root.shown = info }
    }

    spacing: 6

    SectionTitle { Layout.topMargin: 6; title: qsTr("Slice") }
    AppCheckBox {
        Layout.fillWidth: true
        text: qsTr("Show a slice through the cells")
        checked: root.sliced
        enabled: MeshWorkflow.hasMesh
        onToggled: root.sliced = checked
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("A plane through the mesh, each cell it crosses drawn with its edges: the cell sizes, the refinement near surfaces, and the layers inside the mesh, as one surface rather than every cell. Hide the patches or make the mesh see-through to see it.")
    }
    UnitButtonRow {
        Layout.fillWidth: true
        visible: root.sliced
        units: [{ id: "0", label: qsTr("Across X") }, { id: "1", label: qsTr("Across Y") }, { id: "2", label: qsTr("Across Z") }]
        current: String(root.axis)
        onChosen: function(id) { root.axis = Number(id) }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: root.sliced
        spacing: 6
        Slider {
            Layout.fillWidth: true
            from: 0
            to: 1
            value: root.fraction
            onMoved: root.fraction = value
        }
        Label {
            Layout.preferredWidth: 90
            horizontalAlignment: Text.AlignRight
            font.pixelSize: 11
            color: Style.textColor
            text: root.shown.at !== undefined && !root.shown.error
                  ? qsTr("%1 = %2 m").arg(["x", "y", "z"][root.axis]).arg(Number(root.shown.at).toPrecision(4)) : ""
        }
    }
    Label {
        Layout.fillWidth: true
        visible: root.sliced && (root.shown.error || root.shown.cells !== undefined)
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: root.shown.error ? Style.errorColor : Style.textColor
        text: root.shown.error ? root.shown.error
              : root.drawing ? qsTr("%L1 cells cut").arg(root.shown.cells) : ""
    }
}
