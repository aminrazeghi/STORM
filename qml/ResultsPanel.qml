import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import PhysicsSetup
import Results
import Simulation
import "."

// The Results tab: a saved time's field on the patches, and contours, a slice, and
// streamlines, drawn in the view (VtkViewport.showResults) while the tab shows
ColumnLayout {
    id: root

    // "fields", "contour", "slice", or "streamlines"
    property string tool: "fields"
    property var viewport: null
    property bool active: false
    // {bounds: [xMin, xMax, ...]} of the mesh shown, for sensible starting places
    property var meshInfo: null

    // What is asked for, kept for the session
    property string time: ""
    property string field: "p"
    property int component: -1
    property bool autoRange: true
    property var range: [0, 1]
    property bool contourOn: false
    property string contourField: "p"
    property var contourValues: []
    property bool sliceOn: false
    property var sliceOrigin: null
    property var sliceNormal: [0, 0, 1]
    property bool streamlinesOn: false
    property var seedFrom: null
    property var seedTo: null
    property int seeds: 20
    // What the view reports back
    property var shown: ({})
    property string error: ""

    readonly property var bounds: meshInfo && meshInfo.bounds ? meshInfo.bounds : [0, 1, 0, 1, 0, 1]
    readonly property var centre: [(bounds[0] + bounds[1]) / 2, (bounds[2] + bounds[3]) / 2, (bounds[4] + bounds[5]) / 2]
    readonly property var fields: shown.fields || []
    readonly property var currentField: fields.find(function(entry) { return entry.name === root.field })
    readonly property var paAddon: ((view.addons || {}).pressurePa) || ({})
    property var view: ({})

    function request() {
        const asked = { caseDirectory: ProjectManager.caseDirectory, field: field, component: component }
        if (time !== "")
            asked.time = Number(time)
        if (!autoRange)
            asked.range = range
        if (contourOn && contourValues.length > 0)
            asked.contour = { field: contourField, values: contourValues }
        if (sliceOn)
            asked.slice = { origin: sliceOrigin || centre, normal: sliceNormal }
        if (streamlinesOn)
            asked.streamlines = { from: seedFrom || [bounds[0], bounds[2], centre[2]], to: seedTo || [bounds[0], bounds[3], centre[2]], seeds: seeds }
        return asked
    }
    function show() {
        if (active && viewport && Results.hasResults)
            viewport.showResults(request())
    }
    // Several edits in a row draw once
    Timer { id: redraw; interval: 150; onTriggered: root.show() }
    function schedule() { redraw.restart() }

    onActiveChanged: {
        if (active) {
            Results.refresh()
            view = PhysicsSetup.hasSolver ? PhysicsSetup.regionView() : ({})
            show()
        } else if (viewport) {
            viewport.clearResults()
        }
    }
    onTimeChanged: schedule()
    onFieldChanged: schedule()
    onComponentChanged: schedule()
    onAutoRangeChanged: schedule()
    onRangeChanged: if (!autoRange) schedule()
    onContourOnChanged: schedule()
    onContourValuesChanged: schedule()
    onContourFieldChanged: schedule()
    onSliceOnChanged: schedule()
    onSliceOriginChanged: schedule()
    onSliceNormalChanged: schedule()
    onStreamlinesOnChanged: schedule()
    onSeedFromChanged: schedule()
    onSeedToChanged: schedule()
    onSeedsChanged: schedule()

    Connections {
        target: root.viewport
        function onResultsShown(info) {
            root.shown = info
            root.error = ""
            if (root.autoRange)
                root.range = info.range
        }
        function onResultsFailed(message) { root.error = message }
    }
    Connections {
        target: Simulation
        function onResultsChanged() { Results.refresh(); root.schedule() }
    }
    Connections {
        target: PhysicsSetup
        function onRegionChanged() { if (root.active) root.view = PhysicsSetup.regionView() }
    }

    spacing: 0

    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 0

            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: 10
                spacing: 6

                Label {
                    Layout.fillWidth: true
                    visible: !Results.hasResults
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Style.textColor
                    text: qsTr("No results yet: run the case in the Run tab.")
                }
                Label {
                    Layout.fillWidth: true
                    visible: root.error !== ""
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Style.errorColor
                    text: root.error
                }

                // ── The field on the patches ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "fields" && Results.hasResults
                    spacing: 4
                    ChoiceSettingRow {
                        Layout.fillWidth: true
                        label: qsTr("Time")
                        value: root.time !== "" ? root.time : (Results.times.length > 0 ? Results.times[Results.times.length - 1] : "")
                        choices: Results.times
                        onEdited: function(text) { root.time = text }
                    }
                    ChoiceSettingRow {
                        Layout.fillWidth: true
                        label: qsTr("Colour by")
                        value: root.field
                        choices: root.fields.map(function(entry) { return entry.name })
                        labels: root.fields.map(function(entry) { return PhysicsSetup.symbol(entry.name) })
                        onEdited: function(text) { root.field = text; root.component = -1; root.autoRange = true }
                    }
                    ChoiceSettingRow {
                        Layout.fillWidth: true
                        visible: root.currentField !== undefined && root.currentField.components > 1
                        label: qsTr("Component")
                        value: ["Magnitude", "X", "Y", "Z"][root.component + 1]
                        choices: ["Magnitude", "X", "Y", "Z"]
                        onEdited: function(text) { root.component = ["Magnitude", "X", "Y", "Z"].indexOf(text) - 1 }
                    }
                    AppCheckBox {
                        text: qsTr("Range from the field")
                        checked: root.autoRange
                        onToggled: root.autoRange = checked
                    }
                    SettingRow { Layout.fillWidth: true; label: qsTr("Minimum"); enabled: !root.autoRange; value: root.range[0]; onEdited: function(n) { root.range = [n, root.range[1]] } }
                    SettingRow { Layout.fillWidth: true; label: qsTr("Maximum"); enabled: !root.autoRange; value: root.range[1]; onEdited: function(n) { root.range = [root.range[0], n] } }

                    SectionTitle { title: qsTr("Pressure in Pa"); Layout.topMargin: 8; visible: root.paAddon.available === true }
                    Label {
                        Layout.fillWidth: true
                        visible: root.paAddon.available === true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: qsTr("This solver's p is kinematic (m²/s²). The run can also write static(p) = ρ p in Pa, with OpenFOAM's pressure function object.")
                    }
                    AddonInstances {
                        Layout.fillWidth: true
                        visible: root.paAddon.available === true
                        addonId: "pressurePa"
                        addon: root.paAddon
                    }
                    AppButton {
                        Layout.fillWidth: true
                        visible: root.paAddon.available === true && (root.paAddon.instances || []).length > 0
                        text: qsTr("Compute for the saved times")
                        enabled: !Simulation.running && Results.hasResults
                        onClicked: Simulation.postProcess()
                    }
                }

                // ── Contours: iso-surfaces of a field ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "contour" && Results.hasResults
                    spacing: 4
                    AppCheckBox { text: qsTr("Show contours"); checked: root.contourOn; onToggled: root.contourOn = checked }
                    ChoiceSettingRow {
                        Layout.fillWidth: true
                        label: qsTr("Of")
                        value: root.contourField
                        choices: root.fields.map(function(entry) { return entry.name })
                        labels: root.fields.map(function(entry) { return PhysicsSetup.symbol(entry.name) })
                        onEdited: function(text) { root.contourField = text }
                    }
                    TextSettingRow {
                        Layout.fillWidth: true
                        label: qsTr("Values")
                        hint: qsTr("Separated by spaces; a vector's magnitude")
                        value: root.contourValues.join(" ")
                        onEdited: function(text) {
                            root.contourValues = text.split(/\s+/).filter(function(word) { return word !== "" && !isNaN(Number(word)) }).map(Number)
                        }
                    }
                    AppButton {
                        text: qsTr("Five values across the range")
                        onClicked: {
                            const entry = root.fields.find(function(item) { return item.name === root.contourField })
                            if (!entry)
                                return
                            const low = entry.range[0], high = entry.range[1]
                            root.contourValues = [1, 2, 3, 4, 5].map(function(i) { return Number((low + (high - low) * i / 6).toPrecision(4)) })
                            root.contourOn = true
                        }
                    }
                }

                // ── A slice through the domain ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "slice" && Results.hasResults
                    spacing: 4
                    AppCheckBox { text: qsTr("Show a slice"); checked: root.sliceOn; onToggled: root.sliceOn = checked }
                    VectorSettingRow { Layout.fillWidth: true; label: qsTr("Point (m)"); value: root.sliceOrigin || root.centre; onEdited: function(v) { root.sliceOrigin = v } }
                    VectorSettingRow { Layout.fillWidth: true; label: qsTr("Normal"); value: root.sliceNormal; onEdited: function(v) { root.sliceNormal = v } }
                    RowLayout {
                        Layout.fillWidth: true
                        AppButton { text: "X"; onClicked: root.sliceNormal = [1, 0, 0] }
                        AppButton { text: "Y"; onClicked: root.sliceNormal = [0, 1, 0] }
                        AppButton { text: "Z"; onClicked: root.sliceNormal = [0, 0, 1] }
                    }
                }

                // ── Streamlines from a line of seeds ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "streamlines" && Results.hasResults
                    spacing: 4
                    AppCheckBox { text: qsTr("Show streamlines of U"); checked: root.streamlinesOn; onToggled: root.streamlinesOn = checked }
                    VectorSettingRow { Layout.fillWidth: true; label: qsTr("Seeds from (m)"); value: root.seedFrom || [root.bounds[0], root.bounds[2], root.centre[2]]; onEdited: function(v) { root.seedFrom = v } }
                    VectorSettingRow { Layout.fillWidth: true; label: qsTr("Seeds to (m)"); value: root.seedTo || [root.bounds[0], root.bounds[3], root.centre[2]]; onEdited: function(v) { root.seedTo = v } }
                    SettingRow { Layout.fillWidth: true; label: qsTr("Seeds"); integer: true; minimum: 1; value: root.seeds; onEdited: function(n) { root.seeds = n } }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 10
                        color: Style.mutedText
                        text: qsTr("Coloured by the field chosen in Fields.")
                    }
                }
            }
        }
    }
}
