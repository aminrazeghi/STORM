import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The Geometry tab's Fluid Domain section: the inside of a solid part, such as a valve
// or a pipe fitting, as an STL of its own for CFD. A point on a wall the fluid wets, and
// a point on the rim of each opening, are picked in the view; the walls are flooded from
// the first up to the rims, and each opening is capped. The panel around it holds the
// main button.
ColumnLayout {
    id: root

    property string stl: ""
    // [xMin, xMax, yMin, yMax, zMin, zMax] of the STL, or undefined
    property var stlBounds: undefined
    property var viewport: null
    property bool active: false

    // [x, y, z] on a wetted wall, or null
    property var seed: null
    // Each as {name, point: [x, y, z]}
    property var openings: []
    // "", "seed", or "rim": what a click in the view sets
    property string picking: ""
    // Which surface along a click: 1 is the nearest. A wetted wall is usually behind the
    // part's outside, and a rim on it.
    property int seedDepth: 1
    property int rimDepth: 1
    readonly property int pickDepth: picking === "rim" ? rimDepth : seedDepth
    property bool seeThrough: true
    // With no openings picked, fluidx finds them: each named opening_<n>, as suggestions
    property bool autoOpenings: false
    // fluidx's parameters: "exact" needs a closed result; "snappy" only warns, and may
    // cap with a disc
    property string mode: "exact"
    property string cap: "auto"
    property double featureAngle: 30
    // 0 is automatic: a ten-thousandth of the part's diagonal
    property double planarTolerance: 0
    property string outputName: ""
    property bool removePart: true
    property bool useLocation: true
    // The last extraction: {id, newId, removed, useLocation, result}
    property var last: null

    readonly property bool hasBounds: stlBounds !== undefined && stlBounds.length === 6
    readonly property double diagonal: hasBounds ? Math.sqrt(Math.pow(stlBounds[1] - stlBounds[0], 2) + Math.pow(stlBounds[3] - stlBounds[2], 2)
                                                             + Math.pow(stlBounds[5] - stlBounds[4], 2)) : 0
    readonly property bool namesValid: openings.every(function(opening, index) {
        return /^[A-Za-z_][A-Za-z0-9_]*$/.test(opening.name) && opening.name !== "walls"
               && openings.findIndex(function(other) { return other.name === opening.name }) === index
    })
    readonly property bool capValid: cap !== "disc" || mode === "snappy"
    readonly property bool ready: MeshWorkflow.fluidDomainAvailable && stl !== "" && !MeshWorkflow.busy && seed !== null
                                  && (openings.length > 0 || autoOpenings) && namesValid && capValid && /^[A-Za-z0-9_][A-Za-z0-9_.-]*$/.test(outputName) && outputName !== stl
    readonly property string blockedReason: !MeshWorkflow.fluidDomainAvailable ? ""
                                            : stl === "" ? qsTr("Import the part's STL first.")
                                            : seed === null ? qsTr("Pick a point on a wall the fluid wets.")
                                            : openings.length === 0 && !autoOpenings ? qsTr("Pick a point on the rim of each opening, or let them be found.")
                                            : !capValid ? qsTr("An oversized disc needs the snappyHexMesh mode, under Advanced.")
                                            : !namesValid ? qsTr("Each opening needs its own name of letters, digits, and _, starting with a letter, other than walls.")
                                            : outputName === stl ? qsTr("Give the fluid domain a name other than the part's.")
                                            : !/^[A-Za-z0-9_][A-Za-z0-9_.-]*$/.test(outputName) ? qsTr("Name the fluid domain with letters, digits, _, -, and .")
                                            : ""

    function run() {
        picking = ""
        MeshWorkflow.extractFluidDomain(stl, {
            seed: seed, openings: openings, autoOpenings: autoOpenings, name: outputName, mode: mode, cap: cap,
            featureAngle: featureAngle, planarTolerance: planarTolerance, removePart: removePart, useLocation: useLocation
        })
    }
    // What an extraction was run with, back after undoing it
    function restore(settings) {
        if (!settings)
            return
        seed = settings.seed !== undefined ? settings.seed : null
        openings = settings.openings !== undefined ? settings.openings : []
        autoOpenings = settings.autoOpenings === true
        outputName = settings.name !== undefined ? settings.name : outputName
        mode = settings.mode !== undefined ? settings.mode : mode
        cap = settings.cap !== undefined ? settings.cap : cap
        featureAngle = settings.featureAngle !== undefined ? settings.featureAngle : featureAngle
        planarTolerance = settings.planarTolerance !== undefined ? settings.planarTolerance : planarTolerance
        removePart = settings.removePart !== false
        useLocation = settings.useLocation !== false
        picking = ""
    }
    function reset() {
        seed = null
        openings = []
        picking = ""
        outputName = stl === "" ? "" : stl + "_fluid"
    }
    // inlet, then outlet, outlet2, outlet3, ...
    function nextName() {
        const taken = openings.map(function(opening) { return opening.name })
        if (taken.indexOf("inlet") < 0)
            return "inlet"
        if (taken.indexOf("outlet") < 0)
            return "outlet"
        for (var number = 2;; number++) {
            if (taken.indexOf("outlet" + number) < 0)
                return "outlet" + number
        }
    }
    function setOpening(index, change) {
        var next = openings.slice()
        next[index] = Object.assign({}, next[index], change)
        openings = next
    }
    function setSeedAxis(axis, value) {
        var next = seed ? seed.slice() : [0, 0, 0]
        next[axis] = value
        seed = next
    }
    function setOpeningAxis(index, axis, value) {
        var point = openings[index].point.slice()
        point[axis] = value
        setOpening(index, { point: point })
    }
    onStlChanged: {
        reset()
        updateFade()
    }

    // The view: what a click picks, the points so far, and the part made see-through
    function updateView() {
        if (!viewport)
            return
        viewport.setPointPicking(active && picking !== "" ? stl : "", pickDepth)
        var markers = []
        if (active) {
            if (seed)
                markers.push({ point: seed, kind: "seed" })
            for (const opening of openings)
                markers.push({ point: opening.point, kind: "rim" })
            if (last && last.result.location && last.newId === stl)
                markers.push({ point: last.result.location, kind: "location" })
        }
        viewport.setPickMarkers(markers, 0.008 * diagonal)
    }
    function scheduleView() { Qt.callLater(updateView) }
    onActiveChanged: {
        scheduleView()
        updateFade()
    }
    onPickingChanged: scheduleView()
    onPickDepthChanged: scheduleView()
    onSeedChanged: scheduleView()
    onOpeningsChanged: scheduleView()
    onDiagonalChanged: scheduleView()
    onLastChanged: scheduleView()

    // Only while the section shows, and back to solid after
    property string fadedStl: ""
    function updateFade() {
        if (!viewport)
            return
        const want = active && seeThrough ? stl : ""
        if (fadedStl === want)
            return
        if (fadedStl !== "")
            viewport.setActorOpacity(fadedStl, 1)
        if (want !== "")
            viewport.setActorOpacity(want, 0.35)
        fadedStl = want
    }
    onSeeThroughChanged: updateFade()
    Component.onCompleted: updateFade()

    Connections {
        target: root.viewport
        function onPointPicked(id, point, normal, diagonal) {
            if (id !== root.stl || !root.active)
                return
            const at = [point.x, point.y, point.z]
            if (root.picking === "seed") {
                // Just off the wall, into the fluid, which the part's normal points to
                const offset = 0.005 * diagonal
                root.seed = [at[0] + normal.x * offset, at[1] + normal.y * offset, at[2] + normal.z * offset]
                root.picking = ""
            } else if (root.picking === "rim") {
                root.openings = root.openings.concat([{ name: root.nextName(), point: at }])
            }
        }
    }
    Connections {
        target: MeshWorkflow
        function onFluidDomainExtracted(id, newId, path, removed, result) {
            root.last = { id: id, newId: newId, removed: removed, useLocation: root.useLocation, result: result }
        }
    }

    spacing: 6

    Label {
        Layout.fillWidth: true
        visible: !MeshWorkflow.fluidDomainAvailable
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.warningColor
        text: qsTr("This build of Ryujin was made without fluidx, which extracts fluid domains.")
    }

    SectionTitle { title: qsTr("Fluid domain"); Layout.topMargin: 6 }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Makes the space inside a solid part, such as a valve or a pipe fitting, an STL of its own: the walls the fluid wets, closed by a cap over each opening. The part must be a closed surface, and each opening's rim a sharp edge.")
    }

    // ── Where the fluid is ──
    SectionTitle { title: qsTr("1. A wall the fluid wets"); Layout.topMargin: 6 }
    AppButton {
        Layout.fillWidth: true
        text: root.picking === "seed" ? qsTr("Click the wall in the view…") : root.seed ? qsTr("Pick Again") : qsTr("Pick in the View")
        primary: root.picking === "seed"
        enabled: root.stl !== "" && !MeshWorkflow.busy
        onClicked: root.picking = root.picking === "seed" ? "" : "seed"
    }
    PointFields {
        Layout.fillWidth: true
        point: root.seed
        onEdited: function(axis, value) { root.setSeedAxis(axis, value) }
    }

    // ── Where it leaves ──
    SectionTitle { title: qsTr("2. The openings"); Layout.topMargin: 6 }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Click on the rim of each opening, where the bore meets the outside. Each becomes a part of its own, named here.")
    }
    AppButton {
        Layout.fillWidth: true
        text: root.picking === "rim" ? qsTr("Done Adding Openings") : qsTr("Add Openings in the View")
        primary: root.picking === "rim"
        enabled: root.stl !== "" && !MeshWorkflow.busy
        onClicked: root.picking = root.picking === "rim" ? "" : "rim"
    }
    // By count, not the list: editing a point replaces the list, and rows made again
    // would lose the focus, so Tab could not go on to the next field
    Repeater {
        model: root.openings.length
        FluidOpeningRow {
            Layout.fillWidth: true
            opening: root.openings[index] || ({ name: "", point: null })
            onRenamed: function(name) { root.setOpening(index, { name: name }) }
            onMoved: function(axis, value) { root.setOpeningAxis(index, axis, value) }
            onRemoved: {
                var next = root.openings.slice()
                next.splice(index, 1)
                root.openings = next
            }
        }
    }

    AppCheckBox {
        text: qsTr("Auto-detect openings (suggestions only)")
        checked: root.autoOpenings
        onToggled: root.autoOpenings = checked
        ToolTip.text: qsTr("With no openings picked, every sharp convex edge can be a rim: each opening the walls reach is capped as opening_1, opening_2, ... and reported as a suggestion to check. Only used while no opening is picked.")
        ToolTip.visible: hovered
        ToolTip.delay: 500
    }
    Label {
        Layout.fillWidth: true
        visible: root.autoOpenings && root.openings.length === 0
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("Every sharp convex edge the walls reach becomes a rim, so a groove or a step inside may be capped too. Check the openings in the result.")
    }

    // ── Picking ──
    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 4
        Label {
            Layout.fillWidth: true
            text: root.picking === "rim" ? qsTr("Surface along a click, for rims") : qsTr("Surface along a click, for the wall")
            font.pixelSize: 11
            color: Style.textColor
        }
        SpinBox {
            id: depthBox
            from: 1
            to: 8
            value: root.pickDepth
            // Turning the box replaces its binding, so it follows by hand: otherwise it
            // shows the wall's depth while rims use their own
            Connections {
                target: root
                function onPickDepthChanged() { depthBox.value = root.pickDepth }
            }
            implicitHeight: 26
            font.pixelSize: 11
            ToolTip.text: qsTr("1 is the surface nearest you. 2 reaches the wall behind it, such as a bore seen through the part.")
            ToolTip.visible: hovered
            ToolTip.delay: 500
            onValueModified: {
                if (root.picking === "rim")
                    root.rimDepth = value
                else
                    root.seedDepth = value
            }
        }
    }
    AppCheckBox {
        text: qsTr("See through the part")
        checked: root.seeThrough
        onToggled: root.seeThrough = checked
    }

    // ── What comes out ──
    SectionTitle { title: qsTr("3. The new STL"); Layout.topMargin: 6 }
    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        Label { text: qsTr("Name"); font.pixelSize: 11; color: Style.textColor; Layout.fillWidth: true }
        TextField {
            Layout.preferredWidth: 150
            implicitHeight: 26
            font.pixelSize: 11
            text: root.outputName
            selectByMouse: true
            color: Style.white
            background: Rectangle { radius: 4; color: Style.fieldColor; border.color: parent.activeFocus ? Style.highlightColor : Style.handleColor }
            onEditingFinished: root.outputName = text.trim()
        }
    }
    Label {
        Layout.fillWidth: true
        visible: root.outputName !== "" && MeshWorkflow.stlNames.indexOf(root.outputName) >= 0 && root.outputName !== root.stl
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.warningColor
        text: qsTr("The project's %1 will be replaced.").arg(root.outputName)
    }
    AppCheckBox {
        text: qsTr("Remove the part from the project")
        checked: root.removePart
        onToggled: root.removePart = checked
        ToolTip.text: qsTr("Every STL in the project is meshed, so the part would be too. Its file stays in the project's geometry folder.")
        ToolTip.visible: hovered
        ToolTip.delay: 500
    }
    AppCheckBox {
        text: qsTr("Mesh inside it with snappyHexMesh")
        checked: root.useLocation
        onToggled: root.useLocation = checked
        ToolTip.text: qsTr("Sets snappyHexMesh's location in mesh to a point inside the fluid, so it meshes the inside")
        ToolTip.visible: hovered
        ToolTip.delay: 500
    }

    AdvancedSection {
        Layout.topMargin: 4
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Label { text: qsTr("Mode"); font.pixelSize: 11; color: Style.textColor; Layout.fillWidth: true }
            ComboBox {
                Layout.preferredWidth: 150
                implicitHeight: 28
                font.pixelSize: 11
                readonly property var values: ["exact", "snappy"]
                model: [qsTr("Exact"), qsTr("snappyHexMesh")]
                currentIndex: values.indexOf(root.mode)
                onActivated: function(index) { root.mode = values[index] }
            }
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 10
            color: Style.mutedText
            text: root.mode === "snappy" ? qsTr("A surface that is not closed only warns, and a cap that cannot be filled may be a disc: for snappyHexMesh, not cfMesh.")
                                         : qsTr("The result must be closed and manifold, so any mesher takes it.")
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Label { text: qsTr("Caps"); font.pixelSize: 11; color: Style.textColor; Layout.fillWidth: true }
            ComboBox {
                id: capBox
                Layout.preferredWidth: 150
                implicitHeight: 28
                font.pixelSize: 11
                readonly property var values: ["auto", "planar", "fill", "disc"]
                model: [qsTr("Automatic"), qsTr("Flat"), qsTr("Filled"), qsTr("Oversized disc")]
                currentIndex: values.indexOf(root.cap)
                onActivated: function(index) { root.cap = values[index] }
            }
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 10
            color: root.cap === "disc" ? Style.warningColor : Style.mutedText
            text: root.cap === "disc" ? qsTr("A disc overlaps the part, so the surface is not closed: snappyHexMesh accepts it, cfMesh does not. It needs the snappyHexMesh mode.")
                                      : qsTr("Automatic caps a flat rim flat and fills any other%1.").arg(root.mode === "snappy" ? qsTr(", or covers it with a disc if that fails") : "")
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Feature angle (degrees)")
            hint: qsTr("Edges sharper than this can be rims")
            value: root.featureAngle
            onEdited: function(number) { if (number > 0 && number < 180) root.featureAngle = number }
        }
        SettingRow {
            Layout.fillWidth: true
            label: qsTr("Flatness tolerance (m)")
            hint: qsTr("How far a rim may stray from a plane and still be capped flat. 0 is automatic: a ten-thousandth of the part's size.")
            value: root.planarTolerance
            onEdited: function(number) { if (number >= 0) root.planarTolerance = number }
        }
        AppButton {
            Layout.fillWidth: true
            text: qsTr("Clear Points")
            enabled: root.seed !== null || root.openings.length > 0
            onClicked: root.reset()
        }
    }

    Label {
        Layout.fillWidth: true
        visible: root.blockedReason !== "" && !MeshWorkflow.busy
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.mutedText
        text: root.blockedReason
    }

    // ── What the last extraction did ──
    FluidDomainResult {
        Layout.fillWidth: true
        Layout.topMargin: 6
        last: root.last
    }
}
