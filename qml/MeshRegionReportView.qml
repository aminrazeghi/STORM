import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// A multi-region mesh as splitMeshRegions made it: each region's cells, the cells in no
// region, the interfaces with their patches, and what went wrong
ColumnLayout {
    id: root

    required property var report

    function count(value) { return Number(value).toLocaleString(Qt.locale(), "f", 0) }
    function colorOf(name) {
        const found = MeshWorkflow.meshRegions.find(function(region) { return region.name === name })
        return found ? found.color : Style.mutedText
    }
    readonly property var kindLabels: ({ "fluid-solid": qsTr("conjugate"), "solid-solid": qsTr("contact"), "fluid-fluid": qsTr("fluid–fluid") })

    spacing: 6

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        ReportRow { label: qsTr("REGION"); value: qsTr("CELLS"); header: true }
        Repeater {
            model: root.report.regions || []
            ReportRow {
                required property var modelData
                required property int index
                label: (modelData.assigned ? "● " : "○ ") + modelData.name + (modelData.type ? "  · " + modelData.type : modelData.assigned ? "" : qsTr("  · no region"))
                value: root.count(modelData.cells)
                status: modelData.assigned ? "" : "warning"
                striped: index % 2 === 1
            }
        }
        ReportRow { label: qsTr("Total"); value: root.count(root.report.totalCells || 0); striped: true }
        ReportRow {
            label: qsTr("In no region")
            value: root.count(root.report.unassignedCells || 0)
            status: (root.report.unassignedCells || 0) > 0 ? "warning" : "ok"
            showsStatus: true
        }
        ReportRow {
            visible: (root.report.parts || 0) > 0
            label: qsTr("Parts with a point")
            value: (root.report.reachedParts || 0) + " / " + (root.report.parts || 0)
            status: (root.report.reachedParts || 0) < (root.report.parts || 0) ? "warning" : "ok"
            showsStatus: true
            striped: true
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        ReportRow { label: qsTr("INTERFACE"); value: qsTr("FACES"); header: true }
        Repeater {
            model: root.report.interfaces || []
            ReportRow {
                required property var modelData
                required property int index
                label: modelData.first + " ↔ " + modelData.second + (modelData.kind ? "  · " + (root.kindLabels[modelData.kind] || modelData.kind) : "")
                value: root.count(modelData.faces)
                striped: index % 2 === 1
                ToolTip.text: qsTr("Patches: %1").arg((modelData.patches || []).join(", "))
                ToolTip.visible: rowHover.hovered && (modelData.patches || []).length > 0
                HoverHandler { id: rowHover }
            }
        }
        Label {
            Layout.fillWidth: true
            visible: (root.report.interfaces || []).length === 0
            font.pixelSize: 11
            color: Style.mutedText
            text: qsTr("No interfaces: no region touches another.")
        }
    }
    Label {
        Layout.fillWidth: true
        visible: (root.report.interfaces || []).length > 0
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("Each interface is a pair of mappedWall patches, A_to_B in region A and B_to_A in B; hover one for their names. Each region's mesh is in constant/ under its name.")
    }
    Repeater {
        model: root.report.issues || []
        Label {
            required property var modelData
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: modelData.severity === "error" ? Style.errorColor : modelData.severity === "warning" ? Style.warningColor : Style.textColor
            text: (modelData.severity === "error" ? "✕  " : modelData.severity === "warning" ? "!  " : "i  ") + modelData.message
        }
    }
}
