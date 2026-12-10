import QtQuick
import QtQuick.Controls
import AppConfig
import FluidDomain
import MeshWorkflow
import "."

// What the ⋮ button on a CAD item's row in the project tree offers
Menu {
    id: root

    property var item: ({})
    signal sectionRequested(string tool, string id)

    function openFor(entry, button) {
        item = entry
        popup(button, 0, button.height)
    }

    MenuItem {
        text: qsTr("Extract Fluid Domain…")
        visible: root.item.kind === "part" && FluidDomain.available
        height: visible ? implicitHeight : 0
        onTriggered: root.sectionRequested("fluid-domain", root.item.id)
    }
    MenuItem {
        text: root.item.converted ? qsTr("Convert to STL Again…") : qsTr("Convert to STL…")
        onTriggered: root.sectionRequested("convert-cad", root.item.id)
    }
    MenuItem {
        text: qsTr("Split by Plane…")
        onTriggered: root.sectionRequested("split-plane:cad", root.item.id)
    }
    // Turning the part's STEP file, for a file whose header does not say which way is up (an
    // Onshape export, or a program STORM does not know); each is undone by Undo. A fluid
    // domain follows its part: turn the part and extract the fluid again
    Menu {
        id: rotateMenu
        title: root.item.kind === "fluid" ? qsTr("Rotate (turn its part instead)") : qsTr("Rotate")
        readonly property bool usable: root.item.kind === "part" && !MeshWorkflow.busy
        MenuItem { text: qsTr("Make Its Y Up"); enabled: rotateMenu.usable; onTriggered: MeshWorkflow.turnCadUp(root.item.id, "+y") }
        MenuItem { text: qsTr("Make Its −Y Up"); enabled: rotateMenu.usable; onTriggered: MeshWorkflow.turnCadUp(root.item.id, "-y") }
        MenuItem { text: qsTr("Make Its X Up"); enabled: rotateMenu.usable; onTriggered: MeshWorkflow.turnCadUp(root.item.id, "+x") }
        MenuItem { text: qsTr("Make Its −X Up"); enabled: rotateMenu.usable; onTriggered: MeshWorkflow.turnCadUp(root.item.id, "-x") }
        MenuItem { text: qsTr("Turn Upside Down"); enabled: rotateMenu.usable; onTriggered: MeshWorkflow.turnCadUp(root.item.id, "-z") }
        MenuSeparator {}
        MenuItem { text: qsTr("90° about Z"); enabled: rotateMenu.usable; onTriggered: MeshWorkflow.rotateCad(root.item.id, "z", 90) }
        MenuItem { text: qsTr("−90° about Z"); enabled: rotateMenu.usable; onTriggered: MeshWorkflow.rotateCad(root.item.id, "z", -90) }
        MenuItem { text: qsTr("180° about Z"); enabled: rotateMenu.usable; onTriggered: MeshWorkflow.rotateCad(root.item.id, "z", 180) }
        MenuSeparator {}
        MenuItem { text: qsTr("90° about X"); enabled: rotateMenu.usable; onTriggered: MeshWorkflow.rotateCad(root.item.id, "x", 90) }
        MenuItem { text: qsTr("−90° about X"); enabled: rotateMenu.usable; onTriggered: MeshWorkflow.rotateCad(root.item.id, "x", -90) }
        MenuItem { text: qsTr("90° about Y"); enabled: rotateMenu.usable; onTriggered: MeshWorkflow.rotateCad(root.item.id, "y", 90) }
        MenuItem { text: qsTr("−90° about Y"); enabled: rotateMenu.usable; onTriggered: MeshWorkflow.rotateCad(root.item.id, "y", -90) }
    }
    MenuItem {
        text: root.item.meshed ? qsTr("Suppress") : qsTr("Unsuppress")
        onTriggered: ProjectManager.setSuppressed(root.item.id, root.item.meshed)
    }
    MenuSeparator {}
    MenuItem {
        text: qsTr("Remove")
        onTriggered: ProjectManager.removeCad(root.item.id)
    }
}
