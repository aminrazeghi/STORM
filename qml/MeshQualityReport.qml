import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// checkMesh's report as tables: the verdict, what the mesh is made of, and each
// quality measure against checkMesh's own limit
ColumnLayout {
    id: root

    required property var report

    readonly property var qualityLabels: ({
        maxAspectRatio: qsTr("Max aspect ratio"),
        maxNonOrthogonality: qsTr("Max non-orthogonality"),
        averageNonOrthogonality: qsTr("Mean non-orthogonality"),
        maxSkewness: qsTr("Max skewness"),
        minVolume: qsTr("Min cell volume")
    })
    readonly property var cellTypeLabels: ({
        hexahedra: qsTr("Hexahedra"), prisms: qsTr("Prisms"), wedges: qsTr("Wedges"), pyramids: qsTr("Pyramids"),
        "tet wedges": qsTr("Tet wedges"), tetrahedra: qsTr("Tetrahedra"), polyhedra: qsTr("Polyhedra")
    })
    function count(value) { return Number(value).toLocaleString(Qt.locale(), "f", 0) }
    function measure(value) {
        const number = Number(value)
        return number !== 0 && (Math.abs(number) < 1e-3 || Math.abs(number) >= 1e6) ? number.toExponential(3) : String(Number(number.toPrecision(4)))
    }
    // "(x y z) (x y z)", the lower and upper corner, as [[x, y, z], [x, y, z]]
    readonly property var corners: ((report.boundingBox || "").match(/\([^)]*\)/g) || []).map(function(corner) {
        return corner.replace(/[()]/g, "").trim().split(/\s+/)
    })

    spacing: 8

    Rectangle {
        id: verdict
        Layout.fillWidth: true
        implicitHeight: 34
        radius: 4
        readonly property color tone: root.report.ok ? Style.successColor : Style.errorColor
        color: Qt.rgba(tone.r, tone.g, tone.b, 0.16)
        border.color: Qt.rgba(tone.r, tone.g, tone.b, 0.5)
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            Text {
                text: root.report.ok ? "✓" : "✕"
                color: verdict.tone
                font.pixelSize: 15
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                text: root.report.ok ? qsTr("Mesh OK") : qsTr("%n check(s) failed", "", root.report.failedChecks || 0)
                color: verdict.tone
                font.pixelSize: 12
                font.bold: true
            }
            Text { text: qsTr("checkMesh"); color: Style.mutedText; font.pixelSize: 10 }
        }
    }

    // ── What it is made of ──
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        ReportRow { label: qsTr("MESH"); value: qsTr("COUNT"); header: true }
        ReportRow { label: qsTr("Cells"); value: root.count(root.report.cells || 0) }
        Repeater {
            model: (root.report.cellTypes || []).filter(function(type) { return type.count > 0 })
            ReportRow {
                required property var modelData
                label: root.cellTypeLabels[modelData.name] || modelData.name
                value: root.count(modelData.count)
                indent: 12
            }
        }
        ReportRow { label: qsTr("Faces"); value: root.count(root.report.faces || 0); striped: true }
        ReportRow { label: qsTr("Points"); value: root.count(root.report.points || 0) }
        ReportRow {
            visible: (root.report.totalVolume || 0) > 0
            label: qsTr("Volume (m³)")
            value: root.measure(root.report.totalVolume)
            striped: true
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.corners.length === 2
        spacing: 0
        ReportRow { label: qsTr("BOUNDS (m)"); value: qsTr("MIN"); limit: qsTr("MAX"); header: true; showsLimit: true; showsStatus: false; limitWidth: 72 }
        Repeater {
            model: root.corners.length === 2 ? ["x", "y", "z"] : []
            ReportRow {
                required property string modelData
                required property int index
                label: modelData
                value: root.measure(root.corners[0][index])
                limit: root.measure(root.corners[1][index])
                showsLimit: true
                showsStatus: false
                limitWidth: 72
                striped: index === 1
            }
        }
    }

    // ── Quality ──
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        ReportRow { label: qsTr("QUALITY"); value: qsTr("VALUE"); limit: qsTr("LIMIT"); header: true; showsLimit: true }
        Repeater {
            model: root.report.quality || []
            ReportRow {
                required property var modelData
                required property int index
                label: root.qualityLabels[modelData.key] || modelData.key
                value: root.measure(modelData.value)
                limit: modelData.limit
                status: modelData.limit === "" ? "" : modelData.status
                showsLimit: true
                striped: index % 2 === 1
            }
        }
    }

    // What checkMesh flagged, in its words
    Repeater {
        model: (root.report.failures || []).concat(root.report.warnings || [])
        Label {
            required property string modelData
            required property int index
            readonly property bool failure: index < (root.report.failures || []).length
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: failure ? Style.errorColor : Style.warningColor
            text: (failure ? "✕  " : "!  ") + modelData
        }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("Mesh quality only: a mesh that passes can still give a poor solution. The Console has checkMesh's full output.")
    }
}
