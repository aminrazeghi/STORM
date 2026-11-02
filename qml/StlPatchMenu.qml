import QtQuick
import QtQuick.Controls
import MeshWorkflow
import "."

// What the ⋮ button on a patch's row offers
Menu {
    id: root

    property var viewport: null
    property var patch: ({})
    signal renameRequested(var patch)

    function openFor(chosen, button) {
        patch = chosen
        popup(button, 0, button.height)
    }
    function setType(type) {
        MeshWorkflow.setStlPatchType(patch.stl, patch.name, type)
    }

    MenuItem { text: qsTr("Rename…"); onTriggered: root.renameRequested(root.patch) }
    Menu {
        title: qsTr("Type")
        MenuItem { text: qsTr("Wall"); checkable: true; checked: root.patch.type === "wall"; onTriggered: root.setType("wall") }
        MenuItem { text: qsTr("Inlet"); checkable: true; checked: root.patch.type === "inlet"; onTriggered: root.setType("inlet") }
        MenuItem { text: qsTr("Outlet"); checkable: true; checked: root.patch.type === "outlet"; onTriggered: root.setType("outlet") }
        MenuItem { text: qsTr("Symmetry"); checkable: true; checked: root.patch.type === "symmetry"; onTriggered: root.setType("symmetry") }
        MenuItem { text: qsTr("Patch"); checkable: true; checked: root.patch.type === "patch"; onTriggered: root.setType("patch") }
    }
    MenuSeparator {}
    // The STL would no longer be closed
    MenuItem {
        text: root.patch.rest ? qsTr("Keeps the STL closed") : qsTr("Delete")
        enabled: !root.patch.rest
        onTriggered: {
            if (root.viewport)
                root.viewport.clearPartSelection()
            MeshWorkflow.removeStlPatch(root.patch.stl, root.patch.name)
        }
    }
}
