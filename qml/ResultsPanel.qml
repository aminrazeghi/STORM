import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import AppConfig
import PhysicsSetup
import Results
import Simulation
import "."

// The Postprocessing tab: a saved time's field on the patches, and isosurfaces, a contour
// plane, and streamlines, drawn in the view (VtkViewport.showResults) while the tab shows.
// What it shows is ResultsSettings, which the project tree also lists and toggles.
ColumnLayout {
    id: root

    // "fields", "isosurfaces", "contour", or "streamlines"
    property string tool: "fields"
    property var viewport: null
    property bool active: false
    // {bounds: [xMin, xMax, ...]} of the mesh shown, for sensible starting places
    property var meshInfo: null

    readonly property var settings: ResultsSettings
    // What the view reports back
    property var shown: ({})
    property string error: ""

    readonly property var bounds: meshInfo && meshInfo.bounds ? meshInfo.bounds : [0, 1, 0, 1, 0, 1]
    readonly property var centre: [(bounds[0] + bounds[1]) / 2, (bounds[2] + bounds[3]) / 2, (bounds[4] + bounds[5]) / 2]
    readonly property double diagonal: Math.sqrt(Math.pow(bounds[1] - bounds[0], 2) + Math.pow(bounds[3] - bounds[2], 2) + Math.pow(bounds[5] - bounds[4], 2))
    // The seed source until one is set: a line through the middle, across the longest side
    // (the flow's likely direction), short of the bounds (SeedSource::defaultSource)
    readonly property var seedSource: settings.seedSource || JSON.parse(Results.defaultSeedSource("line", bounds))
    // A round length about a hundredth of the mesh's diagonal: what dragging the source lands on
    readonly property real step: diagonal > 0 ? Math.pow(10, Math.floor(Math.log10(diagonal / 100))) : 0
    readonly property var fields: shown.fields || []
    readonly property var fieldNames: fields.map(function(entry) { return entry.name })
    readonly property var fieldLabels: fields.map(function(entry) { return PhysicsSetup.symbol(entry.name) })
    // Volume of fluid: the phases in order, with their fractions and colours
    property var phases: []
    readonly property bool byPhase: phases.length >= 2 && fractionNames.length > 0
    // The setup's phases, known before the view has drawn any field: what keeps Phases chosen
    // on opening the tab (the fields shown are none until the first time is drawn)
    readonly property bool setupHasPhases: phaseNames.length >= 2
        && (view.fields || []).some(function(entry) { return entry.name.indexOf("alpha.") === 0 })
    // Colour by: Solid first, then Phases (each cell's main phase) where there are phases,
    // then the fields
    readonly property var colourNames: [":solid"].concat(byPhase ? [":phases"] : []).concat(fieldNames)
    readonly property var colourLabels: [qsTr("Solid")].concat(byPhase ? [qsTr("Phases")] : []).concat(fieldLabels)
    // Streamlines by a field or Solid: a phase is a cell's, not a point's
    readonly property var lineColourNames: [":solid"].concat(fieldNames)
    readonly property var lineColourLabels: [qsTr("Solid")].concat(fieldLabels)
    readonly property var currentField: fields.find(function(entry) { return entry.name === root.settings.field })
    readonly property var paAddon: ((view.addons || {}).pressurePa) || ({})
    property var view: ({})
    // Volume of fluid: the fractions at this time, and the phases in order
    readonly property var fractionNames: fieldNames.filter(function(name) { return name.indexOf("alpha.") === 0 })
    readonly property var phaseNames: {
        const phases = (view.collections || []).find(function(collection) { return collection.name === "phases" })
        return phases ? phases.items.map(function(item) { return item.name }) : []
    }
    // The free surface: half of the first phase's fraction
    function showFreeSurface() {
        if (fractionNames.length === 0)
            return
        settings.isoField = fractionNames[0]
        settings.isoValues = [0.5]
        settings.isoOn = true
    }

    function rangeOf(name) {
        const entry = fields.find(function(item) { return item.name === name })
        return entry ? entry.range : [0, 1]
    }
    function request() {
        const asked = { caseDirectory: ProjectManager.caseDirectory, field: settings.field, component: settings.component,
                        surface: settings.surfaceOn }
        if (settings.time !== "")
            asked.time = Number(settings.time)
        if (!settings.autoRange)
            asked.range = settings.range
        if (settings.isoOn && settings.isoValues.length > 0)
            asked.contour = { field: settings.isoField, values: settings.isoValues }
        if (settings.contourOn)
            asked.slice = { origin: settings.contourOrigin || centre, normal: settings.contourNormal, colour: settings.contourField }
        if (settings.streamlinesOn)
            asked.streamlines = { source: JSON.stringify(seedSource), seeds: settings.seeds, colour: settings.streamlinesField }
        // Each phase's volume, for a case with phase fractions; the phases, for colouring by
        // them and their interfaces
        if (phaseNames.length > 0)
            asked.phaseVolumes = true
        if (phases.length >= 2) {
            asked.phases = phases
            asked.interfaces = settings.interfacesOn
        }
        return asked
    }
    function show() {
        if (active && viewport && Results.hasResults)
            viewport.showResults(request())
    }
    // Each field's name and unit for its legend, from every region's fields
    property var titles: ({})
    // Each phase fraction's two colours, its phases' (PhysicsSetup.phaseColours)
    property var phaseColours: ({})
    function readTitles() {
        const found = {}
        const regions = PhysicsSetup.hasSolver ? PhysicsSetup.regions : []
        for (const region of regions) {
            for (const field of (PhysicsSetup.regionView(region.name).fields || [])) {
                if (!found[field.name] && field.label)
                    found[field.name] = { label: field.label, unit: field.unit || "" }
            }
        }
        titles = found
        phaseColours = PhysicsSetup.hasSolver ? PhysicsSetup.phaseColours() : ({})
        phases = PhysicsSetup.hasSolver ? PhysicsSetup.phaseList() : []
    }
    // The view's left side behind the panels, which a legend at the left keeps clear of
    readonly property real leftInset: viewport && visible ? Math.max(0, root.mapToItem(viewport, width, 0).x) : 0
    function style() {
        return { solidColour: settings.solidColour, colourMap: settings.colourMap, levels: settings.levels,
                 smooth: settings.smoothColours, orientation: settings.legendOrientation,
                 location: settings.legendLocation, format: settings.legendFormat,
                 leftInset: leftInset * Screen.devicePixelRatio, titles: titles,
                 phaseColours: settings.phaseColours ? phaseColours : ({}),
                 meshEdges: settings.meshEdges }
    }
    function applyStyle() {
        if (viewport)
            viewport.setResultsStyle(style())
    }
    onLeftInsetChanged: applyStyle()
    onTitlesChanged: applyStyle()
    onPhaseColoursChanged: applyStyle()
    // Several edits in a row draw once
    Timer { id: redraw; interval: 150; onTriggered: root.show() }
    function schedule() { redraw.restart() }

    // The seed source, while its section shows or the streamlines do; its arrows only in its
    // section, unless hidden
    SeedSourceGizmo {
        viewport: root.viewport
        shown: root.active && Results.hasResults && (root.tool === "streamlines" || root.settings.streamlinesOn)
        handles: root.tool === "streamlines" && root.settings.seedHandles
        source: root.seedSource
        step: root.step
        onEdited: function(source) { root.settings.seedSource = source }
    }

    onActiveChanged: {
        if (active) {
            Results.refresh()
            view = PhysicsSetup.hasSolver ? PhysicsSetup.regionView() : ({})
            readTitles()
            applyStyle()
            // A field the solver does not have (a solid's case has T, no p) becomes its first
            const names = (view.fields || []).map(function(entry) { return entry.name })
            if (names.length > 0) {
                for (const key of ["field", "isoField", "contourField"]) {
                    if (settings[key] !== ":solid" && !(settings[key] === ":phases" && key !== "isoField" && (root.byPhase || root.setupHasPhases))
                            && names.indexOf(settings[key]) < 0)
                        settings[key] = names[0]
                }
            }
            show()
        } else if (viewport) {
            viewport.clearResults()
        }
    }
    Connections {
        target: ResultsSettings
        function onTimeChanged() { root.schedule() }
        function onSurfaceOnChanged() { root.schedule() }
        function onFieldChanged() { root.schedule() }
        function onComponentChanged() { root.schedule() }
        function onAutoRangeChanged() { root.schedule() }
        function onRangeChanged() { if (!root.settings.autoRange) root.schedule() }
        function onIsoOnChanged() { root.schedule() }
        function onIsoFieldChanged() { root.schedule() }
        function onIsoValuesChanged() { root.schedule() }
        function onInterfacesOnChanged() { root.schedule() }
        function onContourOnChanged() { root.schedule() }
        function onContourOriginChanged() { root.schedule() }
        function onContourNormalChanged() { root.schedule() }
        function onContourFieldChanged() { root.schedule() }
        function onStreamlinesOnChanged() { root.schedule() }
        function onSeedSourceChanged() { root.schedule() }
        function onSeedsChanged() { root.schedule() }
        function onStreamlinesFieldChanged() { root.schedule() }
        function onSolidColourChanged() { root.applyStyle() }
        function onColourMapChanged() { root.applyStyle() }
        function onLevelsChanged() { root.applyStyle() }
        function onSmoothColoursChanged() { root.applyStyle() }
        function onLegendOrientationChanged() { root.applyStyle() }
        function onLegendLocationChanged() { root.applyStyle() }
        function onLegendFormatChanged() { root.applyStyle() }
        function onPhaseColoursChanged() { root.applyStyle() }
        function onMeshEdgesChanged() { root.applyStyle() }
    }

    Connections {
        target: root.viewport
        function onResultsShown(info) {
            root.shown = info
            root.error = ""
            if (root.settings.autoRange)
                root.settings.range = info.range
        }
        function onResultsFailed(message) { root.error = message }
    }
    Connections {
        target: Simulation
        function onResultsChanged() { Results.refresh(); root.schedule() }
    }
    Connections {
        target: PhysicsSetup
        function onRegionChanged() { if (root.active) { root.view = PhysicsSetup.regionView(); root.readTitles() } }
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
                    PhaseVolumes {
                        Layout.fillWidth: true
                        volumes: root.shown.phaseVolumes || []
                        domainVolume: root.shown.domainVolume || 0
                        phases: root.phaseNames
                    }
                    ChoiceSettingRow {
                        Layout.fillWidth: true
                        label: qsTr("Time")
                        value: root.settings.time !== "" ? root.settings.time : (Results.times.length > 0 ? Results.times[Results.times.length - 1] : "")
                        choices: Results.times
                        onEdited: function(text) { root.settings.time = text }
                    }
                    AppCheckBox { text: qsTr("Show the patches"); checked: root.settings.surfaceOn; onToggled: root.settings.surfaceOn = checked }
                    AppCheckBox {
                        text: qsTr("Show the mesh's edges")
                        checked: root.settings.meshEdges
                        onToggled: root.settings.meshEdges = checked
                        ToolTip.text: qsTr("Each cell face's edges on the patches, and each cell's on the contour plane: the mesh at this time, so refinement that follows the flow shows as it moves")
                        ToolTip.visible: hovered
                        ToolTip.delay: 400
                    }
                    ChoiceSettingRow {
                        Layout.fillWidth: true
                        label: qsTr("Colour by")
                        value: root.settings.field
                        choices: root.colourNames
                        labels: root.colourLabels
                        onEdited: function(text) { root.settings.field = text; root.settings.component = -1; root.settings.autoRange = true }
                    }
                    ChoiceSettingRow {
                        Layout.fillWidth: true
                        visible: root.currentField !== undefined && root.currentField.components > 1
                        label: qsTr("Component")
                        value: ["Magnitude", "X", "Y", "Z"][root.settings.component + 1]
                        choices: ["Magnitude", "X", "Y", "Z"]
                        onEdited: function(text) { root.settings.component = ["Magnitude", "X", "Y", "Z"].indexOf(text) - 1 }
                    }
                    AppCheckBox {
                        visible: root.settings.field !== ":solid" && root.settings.field !== ":phases"
                        text: qsTr("Range from the field")
                        checked: root.settings.autoRange
                        onToggled: root.settings.autoRange = checked
                    }
                    SettingRow { Layout.fillWidth: true; visible: root.settings.field !== ":solid" && root.settings.field !== ":phases"; label: qsTr("Minimum"); enabled: !root.settings.autoRange; value: root.settings.range[0]; onEdited: function(n) { root.settings.range = [n, root.settings.range[1]] } }
                    SettingRow { Layout.fillWidth: true; visible: root.settings.field !== ":solid" && root.settings.field !== ":phases"; label: qsTr("Maximum"); enabled: !root.settings.autoRange; value: root.settings.range[1]; onEdited: function(n) { root.settings.range = [root.settings.range[0], n] } }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 10
                        color: Style.mutedText
                        text: qsTr("The isosurfaces are coloured by this field too.")
                    }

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

                // ── Isosurfaces of a field at values ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "isosurfaces" && Results.hasResults
                    spacing: 4
                    AppCheckBox { text: qsTr("Show isosurfaces"); checked: root.settings.isoOn; onToggled: root.settings.isoOn = checked }
                    AppCheckBox {
                        visible: root.byPhase
                        text: root.fractionNames.length > 1 ? qsTr("Show each phase's interface, in its colour")
                                                            : qsTr("Show the free surface, in the liquid's colour")
                        checked: root.settings.interfacesOn
                        onToggled: root.settings.interfacesOn = checked
                        ToolTip.text: qsTr("Where each solved phase fraction is 0.5. Two phases that meet have an interface each there, drawn on top of each other")
                        ToolTip.visible: hovered
                        ToolTip.delay: 400
                    }
                    AppButton {
                        Layout.fillWidth: true
                        visible: root.fractionNames.length === 1
                        text: qsTr("Free Surface (%1 = 0.5)").arg(root.fractionNames.length > 0 ? PhysicsSetup.symbol(root.fractionNames[0]) : "α")
                        onClicked: root.showFreeSurface()
                    }
                    PhaseVolumes {
                        Layout.fillWidth: true
                        volumes: root.shown.phaseVolumes || []
                        domainVolume: root.shown.domainVolume || 0
                        phases: root.phaseNames
                    }
                    ChoiceSettingRow {
                        Layout.fillWidth: true
                        label: qsTr("Of")
                        hint: qsTr("A vector's isosurfaces are of its magnitude")
                        value: root.settings.isoField
                        choices: root.fieldNames
                        labels: root.fieldLabels
                        onEdited: function(text) { root.settings.isoField = text }
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 10
                        color: Style.mutedText
                        readonly property var range: root.rangeOf(root.settings.isoField)
                        text: qsTr("From %1 to %2 at this time.").arg(Number(range[0]).toPrecision(4)).arg(Number(range[1]).toPrecision(4))
                    }
                    IsoValueTable {
                        Layout.fillWidth: true
                        values: root.settings.isoValues
                        next: {
                            const range = root.rangeOf(root.settings.isoField)
                            return Number(((range[0] + range[1]) / 2).toPrecision(4))
                        }
                        onEdited: function(values) {
                            root.settings.isoValues = values
                            if (values.length > 0)
                                root.settings.isoOn = true
                        }
                    }
                    AppButton {
                        Layout.fillWidth: true
                        text: qsTr("Five Values Across the Range")
                        onClicked: {
                            const range = root.rangeOf(root.settings.isoField)
                            const low = range[0], high = range[1]
                            root.settings.isoValues = [1, 2, 3, 4, 5].map(function(i) { return Number((low + (high - low) * i / 6).toPrecision(4)) })
                            root.settings.isoOn = true
                        }
                    }
                }

                // ── A contour plane through the domain ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "contour" && Results.hasResults
                    spacing: 4
                    AppCheckBox { text: qsTr("Show the contour plane"); checked: root.settings.contourOn; onToggled: root.settings.contourOn = checked }
                    ChoiceSettingRow {
                        Layout.fillWidth: true
                        label: qsTr("Colour by")
                        hint: qsTr("A vector by its magnitude, over its range at this time")
                        value: root.settings.contourField
                        choices: root.colourNames
                        labels: root.colourLabels
                        onEdited: function(text) { root.settings.contourField = text }
                    }
                    VectorSettingRow { Layout.fillWidth: true; label: qsTr("Point (m)"); value: root.settings.contourOrigin || root.centre; onEdited: function(v) { root.settings.contourOrigin = v } }
                    VectorSettingRow { Layout.fillWidth: true; label: qsTr("Normal"); value: root.settings.contourNormal; onEdited: function(v) { root.settings.contourNormal = v } }
                    RowLayout {
                        Layout.fillWidth: true
                        AppButton { text: "X"; onClicked: root.settings.contourNormal = [1, 0, 0] }
                        AppButton { text: "Y"; onClicked: root.settings.contourNormal = [0, 1, 0] }
                        AppButton { text: "Z"; onClicked: root.settings.contourNormal = [0, 0, 1] }
                    }
                }

                // ── The solid colour, colour map, and legends ──
                ResultsDisplaySection {
                    Layout.fillWidth: true
                    visible: root.tool === "display" && Results.hasResults
                }

                // ── Streamlines from a line of seeds ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.tool === "streamlines" && Results.hasResults
                    spacing: 4
                    AppCheckBox { text: qsTr("Show streamlines of U"); checked: root.settings.streamlinesOn; onToggled: root.settings.streamlinesOn = checked }
                    ChoiceSettingRow {
                        Layout.fillWidth: true
                        label: qsTr("Colour by")
                        hint: qsTr("A vector by its magnitude, over its range at this time")
                        value: root.settings.streamlinesField
                        choices: root.lineColourNames
                        labels: root.lineColourLabels
                        onEdited: function(text) { root.settings.streamlinesField = text }
                    }
                    SeedSourceEditor {
                        Layout.fillWidth: true
                        source: root.seedSource
                        bounds: root.bounds
                        onEdited: function(source) { root.settings.seedSource = source }
                    }
                    SettingRow { Layout.fillWidth: true; label: qsTr("Seeds"); integer: true; minimum: 1; value: root.settings.seeds; onEdited: function(n) { root.settings.seeds = n } }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 10
                        color: Style.mutedText
                        text: qsTr("The seed source is drawn in the view while this section or the streamlines show; a line from its green end to its red one.")
                    }
                    AppCheckBox {
                        text: qsTr("Show the source's arrows in the view")
                        checked: root.settings.seedHandles
                        onToggled: root.settings.seedHandles = checked
                        ToolTip.text: qsTr("Coloured arrows move the source along x, y, or z; the others move a line's ends or resize the shape. It moves on round steps.")
                        ToolTip.visible: hovered
                        ToolTip.delay: 500
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: root.settings.streamlinesOn && !!root.shown.streamlinesNote
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.warningColor
                        text: root.shown.streamlinesNote || ""
                    }
                }
            }
        }
    }
}
