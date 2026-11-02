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
    // Splitting has its own section in the Geometry tab
    signal splitRequested(string id)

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
        MenuItem { text: qsTr("Split by Angle…"); onTriggered: root.splitRequested(root.stlId) }
        MenuItem { text: qsTr("Rename…"); onTriggered: editDialog.start("rename", root.stlId) }
        MenuItem { text: qsTr("Check"); onTriggered: MeshWorkflow.checkStl(root.stlId) }
        MenuSeparator {}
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

    Dialog {
        id: reportDialog
        property string stl: ""
        property var report: ({})
        modal: true
        anchors.centerIn: Overlay.overlay
        width: 360
        title: qsTr("Check of %1").arg(stl)
        standardButtons: Dialog.Ok
        background: Rectangle { color: Style.backgroundColor; border.color: Style.headerColor; radius: 8 }
        contentItem: Label {
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 12
            text: {
                const r = reportDialog.report
                if (!r.complete)
                    return qsTr("surfaceCheck did not finish its report. See the Console.")
                return (r.closed ? qsTr("Closed: yes") : qsTr("Closed: NO, %1 open edges").arg(r.openEdges))
                    + qsTr("\nTriangles: %1\nBounds: %2").arg(r.triangles).arg(r.boundingBox)
                    + (r.illegalTriangles ? qsTr("\nHas illegal triangles.") : "")
                    + qsTr("\n\nThe Console has surfaceCheck's full output.")
            }
        }
    }

    Dialog {
        id: splitDialog
        property string stl: ""
        property var solids: []
        modal: true
        anchors.centerIn: Overlay.overlay
        width: 360
        title: qsTr("Split of %1").arg(stl)
        standardButtons: Dialog.Ok
        background: Rectangle { color: Style.backgroundColor; border.color: Style.headerColor; radius: 8 }
        contentItem: Label {
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 12
            text: splitDialog.solids.length === 0
                  ? qsTr("Unchanged: no faces meet at more than that angle. Try a smaller one.")
                  : qsTr("Now %1 parts: %2").arg(splitDialog.solids.length).arg(splitDialog.solids.join(", "))
        }
    }

    Connections {
        target: MeshWorkflow
        function onStlSplit(id, solids) {
            splitDialog.stl = id
            splitDialog.solids = solids
            splitDialog.open()
        }
        function onStlChecked(id, report) {
            reportDialog.stl = id
            reportDialog.report = report
            reportDialog.open()
        }
    }
}
