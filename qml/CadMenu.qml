import QtQuick
import QtQuick.Controls
import AppConfig
import FluidDomain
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
