import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import FluidDomain
import "."

// Geometry's Fluid Domain section: fluidx on a STEP part of the project. Its bodies, the
// openings found and plugged (orange in the view; a click toggles one), your own plugs for
// openings that are not round bores, and once extracted the regions of the void, of which
// those ticked (blue) are the fluid. The section's buttons extract it and add it to the
// project, where it is meshed in place of the part. fluidx's settings are under Advanced.
ColumnLayout {
    id: root

    // The section shows
    property bool active: false
    // The CAD part it acts on
    property string part: ""
    readonly property var parts: ProjectManager.cadItems.filter(function(item) { return item.kind === "part" })
    readonly property bool ready: FluidDomain.hasModel && !FluidDomain.busy
    function choose(id) {
        if (parts.some(function(item) { return item.id === id }))
            part = id
    }
    function openPart() {
        if (active && part !== "")
            FluidDomain.open(part)
    }
    onActiveChanged: {
        FluidDomain.active = active
        openPart()
    }
    onPartChanged: openPart()
    onPartsChanged: {
        if (!parts.some(function(item) { return item.id === root.part }))
            part = parts.length > 0 ? parts[0].id : ""
    }
    Component.onCompleted: {
        if (part === "" && parts.length > 0)
            part = parts[0].id
    }

    spacing: 6

    Label {
        Layout.fillWidth: true
        visible: !FluidDomain.available
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.warningColor
        text: qsTr("This build of STORM cannot extract fluid domains: it was built without fluidx, which needs OpenCASCADE 7.8 or newer.")
    }

    // ── The part ──
    SectionTitle { title: qsTr("CAD part") }
    ComboBox {
        Layout.fillWidth: true
        implicitHeight: 28
        font.pixelSize: 11
        enabled: root.parts.length > 0 && !FluidDomain.busy
        model: root.parts.map(function(item) { return item.id })
        currentIndex: model.indexOf(root.part)
        onActivated: root.part = currentText
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: root.parts.length === 0
              ? qsTr("Import a STEP assembly (a valve, a manifold, a die) to begin. The fluid is the cavity its bodies enclose.")
              : qsTr("The fluid is the cavity the part's bodies enclose, closed by a plug at each opening that leads out.")
    }

    // ── Status: how far a stage is shows in the Console, which can abort it ──
    Label {
        Layout.fillWidth: true
        visible: FluidDomain.busy || FluidDomain.status !== ""
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.white
        text: FluidDomain.busy ? qsTr("%1… (progress in the Console)").arg(FluidDomain.stage) : FluidDomain.status
    }

    // ── Bodies ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: FluidDomain.hasModel
        spacing: 4
        SectionTitle { title: qsTr("Bodies (%1)").arg(FluidDomain.bodies.length); Layout.topMargin: 6 }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.mutedText
            text: qsTr("Unticked bodies are left out, such as a part inside the flow. Open shells cannot bound the fluid.")
        }
        FluidListButtons { enabled: !FluidDomain.busy; onChosen: function(mode) { FluidDomain.selectBodies(mode) } }
        // In the panel, which scrolls as one
        Column {
            Layout.fillWidth: true
            Repeater {
                model: FluidDomain.bodies
                FluidBodyRow {
                    required property var modelData
                    width: parent.width
                    body: modelData
                }
            }
        }
    }

    // ── Openings ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: FluidDomain.hasModel
        spacing: 4
        SectionTitle { title: qsTr("Openings (%1)").arg(FluidDomain.openings.length); Layout.topMargin: 6 }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.mutedText
            text: qsTr("Ticked openings are plugged, orange in the view, and become the fluid's ports. Leave open those that are not part of the flow, such as bolt holes: click a plug in the view to toggle it, or a row to find it.")
        }
        FluidListButtons {
            enabled: !FluidDomain.busy
            extra: [{ id: "through", label: qsTr("Skip Through-Holes") }]
            onChosen: function(mode) { FluidDomain.selectOpenings(mode) }
        }
        // In the panel, which scrolls as one
        Column {
            Layout.fillWidth: true
            Repeater {
                model: FluidDomain.openings
                FluidOpeningRow {
                    required property var modelData
                    width: parent.width
                    opening: modelData
                }
            }
        }
    }

    // ── Your plugs ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: FluidDomain.hasModel
        spacing: 4
        SectionTitle { title: qsTr("Your plugs (%1)").arg(FluidDomain.userPlugs.length); Layout.topMargin: 6 }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.mutedText
            text: FluidDomain.picking
                  ? qsTr("Click the flat face around the opening's mouth. A round hole gets a cylinder, any other shape the smallest box around it.")
                  : FluidDomain.pickingFace
                    ? qsTr("Click the flat face the openings are cut in, such as a grille or a perforated plate: each of its openings gets a plug, as Pick Opening fits one.")
                    : qsTr("For openings that are not round bores, such as slots and slits: pick one in the view, pick a face to plug all of its openings, or add a plug and move it into place.")
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            AppButton {
                Layout.fillWidth: true
                implicitHeight: 26
                text: FluidDomain.picking ? qsTr("Picking… (Stop)") : qsTr("Pick Opening")
                enabled: !FluidDomain.busy
                onClicked: FluidDomain.picking = !FluidDomain.picking
            }
            AppButton {
                Layout.fillWidth: true
                implicitHeight: 26
                text: FluidDomain.pickingFace ? qsTr("Picking… (Stop)") : qsTr("Pick Face (All Openings)")
                enabled: !FluidDomain.busy
                onClicked: FluidDomain.pickingFace = !FluidDomain.pickingFace
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            AppButton { Layout.fillWidth: true; text: qsTr("Add Round"); implicitHeight: 26; enabled: !FluidDomain.busy; onClicked: FluidDomain.addPlug("cylinder") }
            AppButton { Layout.fillWidth: true; text: qsTr("Add Box"); implicitHeight: 26; enabled: !FluidDomain.busy; onClicked: FluidDomain.addPlug("box") }
            AppButton {
                Layout.fillWidth: true
                implicitHeight: 26
                text: qsTr("Remove All")
                visible: FluidDomain.userPlugs.length > 1
                enabled: !FluidDomain.busy
                onClicked: FluidDomain.removeUserPlugs()
            }
        }
        Label {
            Layout.fillWidth: true
            visible: FluidDomain.userPlugs.length > 0 && FluidDomain.selectedPlug < 0
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.mutedText
            text: qsTr("Click one of your plugs, magenta in the view, to edit it.")
        }
        FluidPlugEditor {
            Layout.fillWidth: true
            visible: FluidDomain.selectedPlug >= 0 && FluidDomain.selectedPlug < FluidDomain.userPlugs.length
            plug: visible ? FluidDomain.userPlugs[FluidDomain.selectedPlug] : ({ index: -1, shape: "cylinder", base: [0, 0, 0], axis: [0, 0, 1], xdir: [1, 0, 0], radius: 0, width: 0, height: 0, length: 0 })
        }
    }

    // ── The fluid ──
    ColumnLayout {
        Layout.fillWidth: true
        visible: FluidDomain.hasModel
        spacing: 4
        SectionTitle { title: qsTr("Fluid"); Layout.topMargin: 6 }
        TextSettingRow {
            Layout.fillWidth: true
            label: qsTr("Name")
            hint: qsTr("The fluid's name in the project, and its STL's")
            value: FluidDomain.fluidName
            onEdited: function(text) { FluidDomain.fluidName = text }
        }
        // The part's fluids: a heat exchanger has a tube side and a shell side
        Label {
            Layout.fillWidth: true
            visible: FluidDomain.partFluids.length > 0
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: FluidDomain.updatesFluid
                  ? qsTr("Fluids of %1 in the project: %2. Adding updates %3; New Fluid keeps other regions as another fluid.")
                    .arg(FluidDomain.part).arg(FluidDomain.partFluids.map(function(fluid) { return fluid.id }).join(", ")).arg(FluidDomain.fluidName)
                  : qsTr("Fluids of %1 in the project: %2. This is a new one.")
                    .arg(FluidDomain.part).arg(FluidDomain.partFluids.map(function(fluid) { return fluid.id }).join(", "))
        }
        Flow {
            Layout.fillWidth: true
            visible: FluidDomain.partFluids.length > 0
            spacing: 4
            Repeater {
                model: FluidDomain.partFluids
                AppButton {
                    required property var modelData
                    text: modelData.id
                    primary: modelData.current
                    enabled: !FluidDomain.busy && !modelData.current
                    onClicked: FluidDomain.openFluid(modelData.id)
                    ToolTip.text: qsTr("Open %1 as it was made").arg(modelData.id)
                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                }
            }
            AppButton {
                text: qsTr("New Fluid")
                enabled: !FluidDomain.busy
                onClicked: FluidDomain.newFluid()
                ToolTip.text: qsTr("Another fluid of this part: keep its regions and add it under a new name")
                ToolTip.visible: hovered
                ToolTip.delay: 500
            }
        }
        Label {
            Layout.fillWidth: true
            visible: !FluidDomain.hasResult
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.mutedText
            text: qsTr("Extract it to see the regions of the cavity.")
        }
        Label {
            Layout.fillWidth: true
            visible: FluidDomain.hasResult && FluidDomain.regions.length > 0
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.white
            text: qsTr("%1 mm³, blue in the view. Tick the regions that are the fluid; a click on one in the view does too.")
                  .arg(Number(FluidDomain.fluidVolume).toLocaleString(Qt.locale(), "f", 1))
        }
        FluidListButtons {
            visible: FluidDomain.hasResult && FluidDomain.regions.length > 1
            enabled: !FluidDomain.busy
            onChosen: function(mode) { FluidDomain.selectRegions(mode) }
        }
        // In the panel, which scrolls as one
        Column {
            Layout.fillWidth: true
            visible: FluidDomain.hasResult
            Repeater {
                model: FluidDomain.regions
                FluidRegionRow {
                    required property var modelData
                    width: parent.width
                    region: modelData
                }
            }
        }
        Label {
            Layout.fillWidth: true
            visible: FluidDomain.hasResult && FluidDomain.ports.length > 0
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: qsTr("Its STL's patches will be walls and %1.").arg(FluidDomain.ports.join(", "))
        }
        Label {
            Layout.fillWidth: true
            visible: FluidDomain.warnings.length > 0
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.warningColor
            text: FluidDomain.warnings.map(function(warning) { return "• " + warning }).join("\n")
        }
        Label {
            Layout.fillWidth: true
            visible: FluidDomain.hasResult && FluidDomain.regions.length === 0
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.warningColor
            text: qsTr("No sealed cavity: it leaks through an opening not plugged or a gap between bodies. Plug the opening, or raise Close Gaps under Advanced to a little more than the clearance.")
        }
        Label {
            Layout.fillWidth: true
            visible: FluidDomain.saved
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.successColor
            text: qsTr("In the project as %1. The Meshing tab turns it into an STL.").arg(FluidDomain.fluidName)
        }
    }

    AdvancedSection {
        Layout.topMargin: 6
        visible: FluidDomain.hasModel

        SectionTitle { title: qsTr("Finding openings") }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Smallest bore radius (mm)")
            value: FluidDomain.settings.min_radius || 0
            onEdited: function(number) { FluidDomain.setSetting("min_radius", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Largest bore radius (mm, 0 any)")
            value: FluidDomain.settings.max_radius || 0
            onEdited: function(number) { FluidDomain.setSetting("max_radius", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Rays that must escape (0 to 1)")
            hint: qsTr("An end of a bore is an opening when this share of the rays shot out of it leave the part")
            value: FluidDomain.settings.ray_fraction || 0
            onEdited: function(number) { FluidDomain.setSetting("ray_fraction", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Rays per ring")
            integer: true
            value: FluidDomain.settings.samples || 0
            onEdited: function(number) { FluidDomain.setSetting("samples", number) }
        }
        AppButton {
            Layout.fillWidth: true
            implicitHeight: 26
            text: qsTr("Find Openings Again")
            enabled: root.ready
            onClicked: FluidDomain.detectOpenings()
        }

        SectionTitle { title: qsTr("Plugs"); Layout.topMargin: 6 }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Depth into the bore (mm)")
            value: FluidDomain.settings.plug_depth || 0
            onEdited: function(number) { FluidDomain.setSetting("plug_depth", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Radius margin (mm)")
            value: FluidDomain.settings.plug_margin || 0
            onEdited: function(number) { FluidDomain.setSetting("plug_margin", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Extension outside (mm)")
            value: FluidDomain.settings.plug_extension || 0
            onEdited: function(number) { FluidDomain.setSetting("plug_extension", number) }
        }

        SectionTitle { title: qsTr("Extraction"); Layout.topMargin: 6 }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Close gaps up to (mm)")
            hint: qsTr("Fills clearances between bodies up to this wide; a little more than the clearance, less than the narrowest passage. 0 is off.")
            value: FluidDomain.settings.close_gaps || 0
            onEdited: function(number) { FluidDomain.setSetting("close_gaps", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Fuzzy tolerance (mm)")
            value: FluidDomain.settings.fuzzy || 0
            onEdited: function(number) { FluidDomain.setSetting("fuzzy", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Envelope margin (mm)")
            value: FluidDomain.settings.envelope_margin || 0
            onEdited: function(number) { FluidDomain.setSetting("envelope_margin", number) }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Smallest region (mm³)")
            value: FluidDomain.settings.min_region_volume || 0
            onEdited: function(number) { FluidDomain.setSetting("min_region_volume", number) }
        }
        AppCheckBox {
            text: qsTr("Parallel")
            checked: FluidDomain.settings.parallel === true
            onToggled: FluidDomain.setSetting("parallel", checked)
        }
        ChoiceSettingRow {
            Layout.fillWidth: true
            label: qsTr("Keep")
            hint: qsTr("Which regions are the fluid when it is extracted")
            choices: ["largest", "ported", "all", "ids"]
            labels: [qsTr("The largest with a port"), qsTr("Every one with a port"), qsTr("Every one"), qsTr("Those ticked")]
            value: FluidDomain.keepMode
            onEdited: function(value) { FluidDomain.keepMode = value }
        }
    }
}
