import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// cfMesh's cell retention: which cells of the octree are kept at the boundary
ColumnLayout {
    id: root

    readonly property var settings: MeshWorkflow.cfMesh

    spacing: 6

    SectionTitle { title: qsTr("Cell retention") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("By default, only cells completely inside the geometry are kept. Keeping the cells that intersect the boundary can leave gaps filled, so the glued-mesh check looks for them.")
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Keep cells intersecting the boundary")
        hint: qsTr("Keeps every cell that the boundary crosses. When on, the patches below are removed instead of kept")
        kind: "bool"
        value: root.settings.keepCellsIntersectingBoundary
        onEdited: function(checked) { MeshWorkflow.setCfMeshField("keepCellsIntersectingBoundary", checked) }
    }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Check for glued mesh")
        hint: qsTr("Looks for a mesh connected over a gap, which the option above can cause")
        kind: "bool"
        value: root.settings.checkForGluedMesh
        onEdited: function(checked) { MeshWorkflow.setCfMeshField("checkForGluedMesh", checked) }
    }
    CfMeshWordList {
        Layout.fillWidth: true
        path: "keepCellsIntersectingPatches"
        title: qsTr("Keep cells in these patches")
        words: root.settings.keepCellsIntersectingPatches
        placeholder: qsTr("Patch or subset name")
    }
    CfMeshWordList {
        Layout.fillWidth: true
        path: "removeCellsIntersectingPatches"
        title: qsTr("Remove cells in these patches")
        words: root.settings.removeCellsIntersectingPatches
        placeholder: qsTr("Patch or subset name")
    }
}
