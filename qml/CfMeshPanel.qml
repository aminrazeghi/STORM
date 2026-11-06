import QtQuick
import QtQuick.Layouts
import MeshWorkflow
import "."

// cfMesh's sections in the right panel, one at a time: the ribbon's tool chooses it
ColumnLayout {
    id: root

    // "cf-mesh", "cf-refine", "cf-layers", "cf-anisotropic", "cf-cells", "cf-patches",
    // "cf-surfaces", or "cf-improve"
    property string section: "cf-mesh"

    spacing: 6

    // Patches picked in the view are for the section that asked, so none is left open
    onSectionChanged: MeshWorkflow.setCfMeshPickTarget("")

    CfMeshBasics {
        Layout.fillWidth: true
        visible: root.section === "cf-mesh"
    }
    CfMeshRefinement {
        Layout.fillWidth: true
        visible: root.section === "cf-refine"
    }
    CfMeshLayers {
        Layout.fillWidth: true
        visible: root.section === "cf-layers"
    }
    CfMeshAnisotropic {
        Layout.fillWidth: true
        visible: root.section === "cf-anisotropic"
    }
    CfMeshCells {
        Layout.fillWidth: true
        visible: root.section === "cf-cells"
    }
    CfMeshPatches {
        Layout.fillWidth: true
        visible: root.section === "cf-patches"
    }
    CfMeshSurfaces {
        Layout.fillWidth: true
        visible: root.section === "cf-surfaces"
    }
    CfMeshImprove {
        Layout.fillWidth: true
        visible: root.section === "cf-improve"
    }
}
