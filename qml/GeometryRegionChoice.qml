import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The region an STL or a CAD item encloses, for a multi-region mesh (conjugate heat
// transfer): none, a fluid, or a solid, named after it, its point found inside it
ColumnLayout {
    id: root

    property string geometryId: ""
    // Read again as the regions change
    readonly property string region: {
        MeshWorkflow.meshRegions
        return geometryId === "" ? "" : MeshWorkflow.geometryRegion(geometryId)
    }
    readonly property var entry: MeshWorkflow.meshRegions.find(function(item) { return item.geometry === root.geometryId && root.geometryId !== "" })

    Layout.fillWidth: true
    spacing: 4
    Label { text: qsTr("Region"); font.pixelSize: 11; color: Style.textColor }
    UnitButtonRow {
        Layout.fillWidth: true
        enabled: root.geometryId !== "" && !MeshWorkflow.busy
        units: [{ id: "", label: qsTr("None") }, { id: "fluid", label: qsTr("Fluid") }, { id: "solid", label: qsTr("Solid") }]
        current: root.region
        onChosen: function(id) { MeshWorkflow.setGeometryRegion(root.geometryId, id) }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: root.entry !== undefined && !root.entry.hasLocation ? Style.warningColor : Style.textColor
        text: root.region === "" ? qsTr("Give it a region to mesh what it encloses as a region of its own (multi-region heat transfer).")
              : root.entry !== undefined && !root.entry.hasLocation
                ? qsTr("No point inside it was found yet: it needs a closed surface (a CAD item, its STL). Set one in Meshing → Point in the Fluid.")
                : qsTr("The %1 region %2: its inside, from the point found in it (Meshing → Point in the Fluid).").arg(root.region).arg(root.entry ? root.entry.name : "")
    }
}
