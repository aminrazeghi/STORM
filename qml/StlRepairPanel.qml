import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The Geometry tab's repairs of one STL with OpenFOAM's tools: surfaceCheck,
// surfaceClean, and surfaceSubset. The panel around it holds the main button.
ColumnLayout {
    id: root

    // "check", "clean", or "subset"
    property string tool: "check"
    property string stl: ""
    // [xMin, xMax, yMin, yMax, zMin, zMax] of the STL, or undefined
    property var stlBounds: undefined
    property var viewport: null
    property bool active: false

    // The last check of each STL, and the last clean or subset of each
    property var reports: ({})
    property var repairs: ({})

    property double minLength: 0
    property double minQuality: 0.001
    property var boxMin: [0, 0, 0]
    property var boxMax: [1, 1, 1]
    property bool keepInside: true

    readonly property bool hasBounds: stlBounds !== undefined && stlBounds.length === 6
    readonly property var report: reports[stl]
    readonly property var repair: repairs[stl] && repairs[stl].tool === tool ? repairs[stl] : undefined
    readonly property bool boxValid: [0, 1, 2].every(function(axis) { return boxMin[axis] < boxMax[axis] })
    readonly property string actionText: tool === "check" ? qsTr("Check") : tool === "clean" ? qsTr("Clean") : qsTr("Apply Subset")
    readonly property bool ready: stl !== "" && !MeshWorkflow.busy && (tool !== "subset" || boxValid)

    function run() {
        if (tool === "check")
            MeshWorkflow.checkStl(stl)
        else if (tool === "clean")
            MeshWorkflow.cleanStl(stl, minLength, minQuality)
        else
            MeshWorkflow.subsetStl(stl, boxMin, boxMax, keepInside)
    }
    function round(number) { return Number(number.toPrecision(1)) }
    // Defaults that follow the STL: edges a ten-thousandth of its size, and a box around it
    // The STL the values were last fitted to, so its reload after a run keeps them
    property string fittedStl: ""
    function fitToStl() {
        // While the view reloads an edited STL, the id is briefly empty
        if (!hasBounds || stl === "" || fittedStl === stl)
            return
        fittedStl = stl
        var diagonal = 0
        for (var axis = 0; axis < 3; axis++)
            diagonal += Math.pow(stlBounds[2 * axis + 1] - stlBounds[2 * axis], 2)
        minLength = diagonal > 0 ? round(Math.sqrt(diagonal) * 1e-4) : 0
        resetBox()
    }
    function resetBox() {
        if (hasBounds) {
            boxMin = [stlBounds[0], stlBounds[2], stlBounds[4]]
            boxMax = [stlBounds[1], stlBounds[3], stlBounds[5]]
        }
    }
    function setBox(kind, axis, value) {
        var corner = (kind === "min" ? boxMin : boxMax).slice()
        corner[axis] = value
        if (kind === "min")
            boxMin = corner
        else
            boxMax = corner
    }
    onStlChanged: fitToStl()
    onHasBoundsChanged: fitToStl()

    // The box in the view: the subset's while it is being set, the STL's own while checking
    readonly property bool showsBox: active && ((tool === "subset" && boxValid) || (tool === "check" && hasBounds))
    // Whether the markers are its box: hidden, it clears only its own, as the Meshing
    // panel draws the location with the same markers (a box fitted to an STL read as a
    // project opened cleared the location's point)
    property bool boxDrawn: false
    function updateBox() {
        if (!viewport)
            return
        if (!showsBox) {
            if (boxDrawn)
                viewport.setSnappyMarkers({})
            boxDrawn = false
            return
        }
        boxDrawn = true
        if (tool === "check")
            viewport.setSnappyMarkers({ regionMin: [stlBounds[0], stlBounds[2], stlBounds[4]],
                                        regionMax: [stlBounds[1], stlBounds[3], stlBounds[5]] })
        else
            viewport.setSnappyMarkers({ regionMin: boxMin, regionMax: boxMax })
    }
    // A length as the panels show it: four significant digits, no trailing zeros
    function length(value) { return String(Number(value.toPrecision(4))) }
    // The STL's extent along an axis: its minimum, maximum, and size
    function extent(axis) {
        var low = stlBounds[2 * axis], high = stlBounds[2 * axis + 1]
        return [length(low), length(high), length(high - low)]
    }
    // After the Meshing panel, which clears the markers as it hides, has had its turn
    function scheduleBox() { Qt.callLater(updateBox) }
    onShowsBoxChanged: scheduleBox()
    onToolChanged: scheduleBox()
    onStlBoundsChanged: if (tool === "check") scheduleBox()
    onBoxMinChanged: scheduleBox()
    onBoxMaxChanged: scheduleBox()

    Connections {
        target: MeshWorkflow
        function onStlChecked(id, report) {
            var next = Object.assign({}, root.reports)
            next[id] = report
            root.reports = next
        }
        // Autosizing the domain after an edit redraws the Meshing panel's markers
        function onStlEdited() { if (root.showsBox) root.scheduleBox() }
        function onStlRepaired(id, tool, before, after) {
            var next = Object.assign({}, root.repairs)
            next[id] = { tool: tool, before: before, after: after }
            root.repairs = next
        }
    }

    spacing: 6

    // ── Check ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.tool === "check"
        spacing: 6
        SectionTitle { title: qsTr("Check"); Layout.topMargin: 6 }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: qsTr("Runs surfaceCheck: whether the surface is closed, which snappyHexMesh needs to tell inside from outside, and whether it has illegal triangles. It changes nothing.")
        }
        // The STL's bounding box, known from the view without a check, and drawn in it
        GridLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            visible: root.hasBounds
            columns: 4
            columnSpacing: 14
            rowSpacing: 3
            Repeater {
                model: [qsTr("Bounding box (m)"), qsTr("Min"), qsTr("Max"), qsTr("Size")]
                Label { required property string modelData; text: modelData; color: Style.mutedText; font.pixelSize: 9; font.bold: true; Layout.fillWidth: index === 0; horizontalAlignment: index === 0 ? Text.AlignLeft : Text.AlignRight; required property int index }
            }
            Repeater {
                model: root.hasBounds ? [0, 1, 2].reduce(function(cells, axis) { return cells.concat(["xyz"[axis]], root.extent(axis)) }, []) : []
                Label { required property string modelData; required property int index; text: modelData; color: index % 4 === 0 ? Style.textColor : Style.white; font.pixelSize: 11; font.family: index % 4 === 0 ? Qt.application.font.family : "monospace"; Layout.fillWidth: index % 4 === 0; horizontalAlignment: index % 4 === 0 ? Text.AlignLeft : Text.AlignRight }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            visible: root.report !== undefined
            spacing: 0
            ReportRow { label: qsTr("Last check"); value: ""; header: true }
            ReportRow {
                label: qsTr("Closed")
                value: !root.report || !root.report.complete ? "?" : root.report.closed ? qsTr("yes") : qsTr("no")
                status: !root.report || !root.report.complete ? "warning" : root.report.closed ? "ok" : "failed"
                showsStatus: true
            }
            ReportRow {
                label: qsTr("Open edges")
                striped: true
                value: root.report ? String(root.report.openEdges) : ""
                status: root.report && root.report.openEdges > 0 ? "failed" : "ok"
                showsStatus: true
            }
            ReportRow {
                label: qsTr("Illegal triangles")
                value: root.report && root.report.illegalTriangles ? qsTr("yes") : qsTr("none")
                status: root.report && root.report.illegalTriangles ? "warning" : "ok"
                showsStatus: true
            }
            ReportRow { label: qsTr("Triangles"); striped: true; value: root.report ? String(root.report.triangles) : ""; showsStatus: true }
        }
        Label {
            Layout.fillWidth: true
            visible: root.report !== undefined
            wrapMode: Text.Wrap
            font.pixelSize: 10
            color: Style.mutedText
            text: root.report && !root.report.complete ? qsTr("surfaceCheck did not finish its report. The Console has its output.")
                                                       : qsTr("The Console has the full output.")
        }
    }

    // ── Clean ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.tool === "clean"
        spacing: 6
        SectionTitle { title: qsTr("Clean"); Layout.topMargin: 6 }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: qsTr("Runs surfaceClean: removes duplicate and illegal triangles, then collapses short edges and thin slivers. The parts keep their names.")
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Minimum edge length (m)")
            hint: qsTr("Edges and triangle heights shorter than this collapse. 0 keeps them.")
            value: root.minLength
            onEdited: function(number) { if (number >= 0) root.minLength = number }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Minimum quality (0 to 1)")
            hint: qsTr("Triangles of worse shape than this collapse; an equilateral one is 1. 0 keeps them.")
            value: root.minQuality
            onEdited: function(number) { if (number >= 0 && number <= 1) root.minQuality = number }
        }
    }

    // ── Subset ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.tool === "subset"
        spacing: 6
        SectionTitle { title: qsTr("Subset by box"); Layout.topMargin: 6 }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: qsTr("Runs surfaceSubset: keeps or removes the triangles whose centres are in the box drawn in the view, such as a stand or a stray piece. The parts keep their names.")
        }
        BoxFields {
            Layout.fillWidth: true
            min: root.boxMin
            max: root.boxMax
            onEdited: function(kind, axis, value) { root.setBox(kind, axis, value) }
        }
        AppButton {
            Layout.fillWidth: true
            text: qsTr("Box Around the STL")
            enabled: root.hasBounds
            onClicked: root.resetBox()
        }
        ButtonGroup { id: sideGroup }
        RadioButton {
            ButtonGroup.group: sideGroup
            checked: root.keepInside
            text: qsTr("Keep what is inside, remove the rest")
            font.pixelSize: 11
            onClicked: root.keepInside = true
        }
        RadioButton {
            ButtonGroup.group: sideGroup
            checked: !root.keepInside
            text: qsTr("Remove what is inside")
            font.pixelSize: 11
            onClicked: root.keepInside = false
        }
        Label {
            Layout.fillWidth: true
            visible: !root.boxValid
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.warningColor
            text: qsTr("Each minimum must be below its maximum.")
        }
        Label {
            Layout.fillWidth: true
            visible: MeshWorkflow.stlPatches.some(function(patch) { return patch.stl === root.stl && !patch.rest })
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: qsTr("A patch keeps its parts that remain, and goes if none do.")
        }
    }

    // ── What the last clean or subset did ──
    Label {
        Layout.fillWidth: true
        visible: root.repair !== undefined
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.successColor
        text: !root.repair ? ""
              : root.repair.before === root.repair.after
                ? qsTr("Last run changed nothing: %1 triangles, so the file was kept.").arg(root.repair.after)
                : qsTr("Last run: %1 → %2 triangles.").arg(root.repair.before).arg(root.repair.after)
    }
    Label {
        Layout.fillWidth: true
        visible: root.tool !== "check"
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("This changes the project's copy and cannot be undone here; the file you imported is not touched.")
    }
    Label {
        Layout.fillWidth: true
        visible: root.tool !== "check" && MeshWorkflow.hasMesh
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.warningColor
        text: qsTr("The mesh in the case will not follow until you generate it again.")
    }
}
