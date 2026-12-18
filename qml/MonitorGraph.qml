import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import STORM 1.0
import Monitors
import Simulation
import "."

// One graph of the monitor graphs panel: a header that folds it, with its state and
// latest value so it reads folded too; then its curves against time, a legend whose
// entries show or hide them, and what the value means. A monitor with no time series
// (fields, surfaces) says what it writes instead. With residuals, the solver's residuals.
ColumnLayout {
    id: root

    property string name: ""
    property bool residuals: false
    property bool collapsed: false
    // Curve name → shown, where the user chose; the rest as the monitor says
    property var curveChoices: ({})
    signal toggled()
    signal curveToggled(string curve, bool shown)

    readonly property var info: { Monitors.revision; return residuals ? ({}) : Monitors.monitor(root.name) }
    // The residuals' curves are the plot's, one per equation
    readonly property var curves: residuals ? residualPlot.legend : (info.curves || [])
    function isShown(curve) { return curveChoices[curve.name] !== undefined ? curveChoices[curve.name] : curve.shown }
    readonly property var shownCurves: curves.filter(function(curve) { return root.isShown(curve) })
    // A vector's components are listed on request, or while one is shown
    property bool listComponents: false
    readonly property bool hasComponents: curves.some(function(curve) { return curve.secondary })
    readonly property var legendCurves: curves.filter(function(curve) { return !curve.secondary || root.listComponents || root.isShown(curve) })
    function number(value) {
        if (value === undefined || value === null)
            return ""
        const magnitude = Math.abs(value)
        return magnitude !== 0 && (magnitude < 1e-3 || magnitude >= 1e5) ? Number(value).toExponential(3) : Number(value).toPrecision(4)
    }
    readonly property string unit: info.unit ? " " + info.unit : ""
    // What a folded graph shows: the first shown curve's latest value, or its state
    readonly property string summary: {
        if (residuals) {
            const fields = Simulation.residualFields
            return fields.length === 0 ? qsTr("Not run yet") : qsTr("Time %1").arg(number(Simulation.currentTime))
        }
        // Up to three values, as a minimum and maximum, or a force's components
        const values = shownCurves.filter(function(curve) { return curve.latest !== undefined && curve.latest !== null })
                                  .slice(0, 3).map(function(curve) { return root.number(curve.latest) })
        if (values.length > 0)
            return values.join(" / ") + unit
        return info.state === "files" ? qsTr("No graph") : info.state === "invalid" ? qsTr("Check its settings")
             : info.state === "unavailable" ? qsTr("Not written") : info.state === "waiting" ? qsTr("Waiting…")
             : info.state === "failed" ? qsTr("Nothing recorded") : qsTr("Not run yet")
    }

    spacing: 4

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 26
        radius: 4
        color: headerMouse.containsMouse ? Style.hoverColor : Style.panelAltColor
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 8
            spacing: 6
            Text { text: root.collapsed ? "▸" : "▾"; color: Style.mutedText; font.pixelSize: 11 }
            MonitorStateDot {
                visible: !root.residuals
                state: root.info.state || ""
                message: root.info.message || ""
            }
            Text {
                id: title
                text: root.residuals ? qsTr("Residuals") : root.name
                color: Style.white
                font.pixelSize: 12
                font.bold: true
                elide: Text.ElideRight
                Layout.maximumWidth: root.width * 0.45
            }
            // The kind gives way first, then the values
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 0
                text: root.residuals ? "" : (root.info.label || "")
                color: Style.mutedText
                font.pixelSize: 10
                elide: Text.ElideRight
            }
            Text {
                // On a narrow panel the values are cut short; the legend has them whole
                Layout.maximumWidth: Math.max(40, root.width - title.width - 60)
                elide: Text.ElideRight
                text: root.summary
                color: Style.textColor
                font.pixelSize: 11
                font.family: "monospace"
            }
        }
        MouseArea {
            id: headerMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.toggled()
        }
    }

    ResidualPlot {
        id: residualPlot
        Layout.fillWidth: true
        Layout.preferredHeight: 170
        visible: root.residuals && !root.collapsed
        source: Simulation
        hidden: root.curves.filter(function(curve) { return !root.isShown(curve) }).map(function(curve) { return curve.name })
        textColor: Style.textColor
        gridColor: Style.handleColor
    }

    MonitorPlot {
        Layout.fillWidth: true
        Layout.preferredHeight: 150
        visible: !root.residuals && !root.collapsed && root.info.output === "series"
                 && root.info.state !== "invalid" && root.info.state !== "unavailable"
        source: Monitors
        monitor: root.name
        shown: root.shownCurves.map(function(curve) { return curve.name })
        textColor: Style.textColor
        gridColor: Style.handleColor
    }

    // The legend: a curve each, its latest value, and where a minimum or maximum is
    Flow {
        Layout.fillWidth: true
        visible: !root.collapsed && root.curves.length > 0
        spacing: 4
        Repeater {
            model: root.legendCurves
            MonitorLegendEntry {
                required property var modelData
                curve: modelData
                maximumWidth: root.width
                shown: root.isShown(modelData)
                value: root.number(modelData.latest)
                onClicked: root.curveToggled(modelData.name, !shown)
            }
        }
        Text {
            visible: root.hasComponents
            height: 20
            verticalAlignment: Text.AlignVCenter
            text: root.listComponents ? qsTr("Fewer") : qsTr("Components…")
            color: Style.lightBlue
            font.pixelSize: 10
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.listComponents = !root.listComponents
            }
        }
    }
    Label {
        Layout.fillWidth: true
        visible: !root.residuals && !root.collapsed && (root.info.explain || "") !== "" && root.shownCurves.length > 0
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.textColor
        text: root.info.explain || ""
    }
    Label {
        Layout.fillWidth: true
        visible: !root.collapsed && (root.residuals ? Simulation.message !== "" : (root.info.message || "") !== "")
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: root.residuals ? (Simulation.state === "failed" ? Style.errorColor : Style.mutedText)
               : root.info.state === "failed" || root.info.state === "invalid" ? Style.errorColor
               : root.info.state === "unavailable" ? Style.warningColor : Style.mutedText
        text: root.residuals ? Simulation.message : (root.info.message || "")
    }
}
