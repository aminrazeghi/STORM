import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// What the ⋮ button on an STL's row in the project tree offers
Item {
    id: root

    required property var actorModel
    property var viewport: null
    property int row: -1
    readonly property string stlId: row >= 0 && row < actorModel.count ? actorModel.get(row).actorId : ""
    property bool stlVisible: true
    // Splitting and the repairs have their own sections in the Geometry tab:
    // "split", "check", "clean", or "subset"
    signal sectionRequested(string tool, string id)

    function openFor(index, button) {
        row = index
        stlVisible = actorModel.get(index).visible
        opacitySlider.value = 1 - actorModel.get(index).actorOpacity
        menu.popup(button, 0, button.height)
    }
    function setVisible(visible) {
        actorModel.setProperty(row, "visible", visible)
        if (viewport)
            viewport.setActorVisible(stlId, visible)
    }

    function rowOf(id) {
        for (var i = 0; i < actorModel.count; i++) {
            if (actorModel.get(i).actorId === id)
                return i
        }
        return -1
    }
    function startEdit(kind, id) {
        row = rowOf(id)
        editDialog.start(kind, id)
    }
    function setVisibleById(id, visible) {
        row = rowOf(id)
        setVisible(visible)
    }

    Menu {
        id: menu

        MenuItem { text: qsTr("Scale…"); onTriggered: editDialog.start("scale", root.stlId) }
        MenuItem { text: qsTr("Translate…"); onTriggered: editDialog.start("translate", root.stlId) }
        MenuItem { text: qsTr("Rotate…"); onTriggered: editDialog.start("rotate", root.stlId) }
        MenuItem { text: qsTr("Split by Angle…"); onTriggered: root.sectionRequested("split", root.stlId) }
        MenuItem { text: qsTr("Split by Plane…"); onTriggered: root.sectionRequested("split-plane", root.stlId) }
        MenuItem { text: qsTr("Rename…"); onTriggered: editDialog.start("rename", root.stlId) }
        MenuItem { text: qsTr("Check…"); onTriggered: root.sectionRequested("check", root.stlId) }
        MenuItem { text: qsTr("Clean…"); onTriggered: root.sectionRequested("clean", root.stlId) }
        MenuItem { text: qsTr("Subset…"); onTriggered: root.sectionRequested("subset", root.stlId) }
        MenuSeparator {}
        // Every part at once, to name them one patch (Ctrl+P): a model of many parts, such as a
        // motorbike's 67, would otherwise take a Ctrl+click each
        MenuItem {
            readonly property var parts: MeshWorkflow.stlParts[root.stlId] || []
            text: qsTr("Select All Parts")
            enabled: root.viewport !== null && parts.length > 0
            onTriggered: root.viewport.selectParts(root.stlId, parts)
        }
        MenuItem {
            readonly property bool suppressed: ProjectManager.suppressed.indexOf(root.stlId) >= 0
            text: suppressed ? qsTr("Unsuppress") : qsTr("Suppress")
            onTriggered: ProjectManager.setSuppressed(root.stlId, !suppressed)
        }
        MenuItem { text: root.stlVisible ? qsTr("Hide") : qsTr("Show"); onTriggered: root.setVisible(!root.stlVisible) }
        MenuItem { text: qsTr("Transparency…"); onTriggered: opacityPopup.open() }
    }

    StlEditDialog {
        id: editDialog
        onRenameAccepted: function(id, newId) {
            if (!MeshWorkflow.renameStl(id, newId))
                return
            // Before the viewport's list arrives, so the row keeps its state
            root.actorModel.setProperty(root.row, "actorId", newId)
            if (root.viewport)
                root.viewport.renameActor(id, newId)
        }
    }

    Dialog {
        id: opacityPopup
        anchors.centerIn: Overlay.overlay
        width: 300
        title: qsTr("Transparency of %1").arg(root.stlId)
        background: Rectangle { color: Style.backgroundColor; border.color: Style.headerColor; radius: 8 }
        contentItem: RowLayout {
            spacing: 8
            Slider {
                id: opacitySlider
                Layout.fillWidth: true
                from: 0
                to: 0.95
                onMoved: {
                    root.actorModel.setProperty(root.row, "actorOpacity", 1 - value)
                    if (root.viewport)
                        root.viewport.setActorOpacity(root.stlId, 1 - value)
                }
            }
            Label { text: Math.round(opacitySlider.value * 100) + "%"; color: Style.textColor; font.pixelSize: 11 }
        }
    }

}
