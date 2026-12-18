import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import Simulation
import "."

// The solver's setup in the project tree: physics, each patch's condition, initial
// conditions, numerics, monitors, and the run. Choosing a row opens its section.
ColumnLayout {
    id: root

    property var chosen: ({})
    signal itemChosen(var item)

    property var view: ({})
    function refresh() { view = PhysicsSetup.hasSolver ? PhysicsSetup.regionView() : ({}) }
    Component.onCompleted: refresh()
    Connections {
        target: PhysicsSetup
        function onRegionChanged() { root.refresh() }
        function onSolverChanged() { root.refresh() }
    }
    property bool physicsOpen: true
    property bool patchesOpen: true
    property bool monitorsOpen: true
    property bool graphsShown: true
    signal graphsToggled()

    readonly property var turbulence: (view.options || []).find(function(option) { return option.module === "turbulence" })
    // Every monitor, with a badge for what it watches; one this solver or OpenFOAM cannot
    // record is listed too, as its section says why
    readonly property var badges: ({ points: "POINT", patches: "PATCH", forces: "FORCE", fields: "FIELD",
                                     solution: "SOLVE", walls: "WALL", heat: "HEAT", averages: "AVG" })
    readonly property var monitors: {
        const list = []
        const addons = view.addons || {}
        for (const id in addons) {
            const addon = addons[id]
            if (addon.category !== "monitor")
                continue
            const badge = badges[(addon.monitor || {}).group] || "MON"
            for (const instance of (addon.instances || []))
                list.push({ name: instance.item, badge: badge, tool: "monitors" })
            for (const name of (addon.dormant || []))
                list.push({ name: name, badge: badge, tool: "monitors", dormant: true })
        }
        return list.sort(function(a, b) { return a.name.localeCompare(b.name) })
    }
    function section(tab, tool) { return { kind: "section", tab: tab, tool: tool } }
    function isChosen(tab, tool) { return chosen.kind === "section" && chosen.tab === tab && chosen.tool === tool }

    spacing: 0
    visible: PhysicsSetup.hasSolver

    TreeHeader {
        Layout.fillWidth: true
        label: qsTr("Physics")
        summary: PhysicsSetup.solver
        iconSource: "../icons/tool-solver.svg"
        expanded: root.physicsOpen
        selected: root.isChosen("physics", "solver")
        onToggled: root.physicsOpen = !root.physicsOpen
        onTapped: root.itemChosen(root.section("physics", "solver"))
    }
    Column {
        Layout.fillWidth: true
        visible: root.physicsOpen
        PatchTableRow {
            width: parent.width
            indent: 30
            badge: "TURBULENCE"
            editable: false
            visible: root.turbulence !== undefined
            name: root.turbulence ? String(root.turbulence.value) : ""
            active: root.isChosen("physics", "turbulence")
            onTapped: root.itemChosen(root.section("physics", "turbulence"))
        }
        PatchTableRow {
            width: parent.width
            indent: 30
            badge: "MAT"
            editable: false
            visible: ((root.view.material || {}).name || "") !== ""
            name: (root.view.material || {}).name || ""
            active: root.isChosen("physics", "transport")
            onTapped: root.itemChosen(root.section("physics", "transport"))
        }
        Repeater {
            model: ((root.view.addons || {}).heatSource || {}).instances || []
            PatchTableRow {
                required property var modelData
                width: parent.width
                indent: 30
                badge: "HEAT"
                editable: false
                name: modelData.item
                active: root.isChosen("physics", "heat-sources")
                onTapped: root.itemChosen(root.section("physics", "heat-sources"))
            }
        }
    }

    TreeHeader {
        Layout.fillWidth: true
        label: qsTr("Boundary Conditions")
        summary: qsTr("%n patch(es)", "", (root.view.patches || []).length)
        iconSource: "../icons/tool-patch.svg"
        expanded: root.patchesOpen
        selected: root.isChosen("boundaries", "patches")
        onToggled: root.patchesOpen = !root.patchesOpen
        onTapped: root.itemChosen(root.section("boundaries", "patches"))
    }
    Column {
        Layout.fillWidth: true
        visible: root.patchesOpen
        Repeater {
            model: root.view.patches || []
            PatchTableRow {
                required property var modelData
                width: parent.width
                indent: 30
                badge: (modelData.role || "?").toUpperCase().slice(0, 5)
                editable: false
                swatch: Style.patchColor(modelData.role === "opening" ? "outlet" : modelData.role === "interface" ? "wall" : modelData.role)
                name: modelData.name
                active: root.chosen.kind === "bcPatch" && root.chosen.id === modelData.name
                onTapped: root.itemChosen({ kind: "bcPatch", id: modelData.name })
            }
        }
    }

    TreeHeader {
        Layout.fillWidth: true
        label: qsTr("Initial Conditions")
        iconSource: "../icons/tool-fields.svg"
        expandable: false
        selected: root.isChosen("boundaries", "initial")
        onTapped: root.itemChosen(root.section("boundaries", "initial"))
    }
    TreeHeader {
        Layout.fillWidth: true
        label: qsTr("Numerics")
        summary: PhysicsSetup.solverInfo.algorithm ? String(PhysicsSetup.solverInfo.algorithm).toUpperCase() : ""
        iconSource: "../icons/tool-numerics.svg"
        expandable: false
        selected: root.isChosen("numerics", "discretization")
        onTapped: root.itemChosen(root.section("numerics", "discretization"))
    }
    TreeHeader {
        Layout.fillWidth: true
        label: qsTr("Monitors")
        summary: root.monitors.length === 0 ? qsTr("None") : qsTr("%n monitor(s)", "", root.monitors.length)
        iconSource: "../icons/tool-location.svg"
        expanded: root.monitorsOpen
        expandable: root.monitors.length > 0
        selected: root.isChosen("run", "monitors")
        onToggled: root.monitorsOpen = !root.monitorsOpen
        onTapped: root.itemChosen(root.section("run", "monitors"))

        // The graphs panel, shown on the Run tab
        EyeToggle {
            shown: root.graphsShown
            what: qsTr("the monitor graphs")
            onSwitched: root.graphsToggled()
        }
    }
    Column {
        Layout.fillWidth: true
        visible: root.monitorsOpen
        Repeater {
            model: root.monitors
            PatchTableRow {
                required property var modelData
                width: parent.width
                indent: 30
                badge: modelData.badge
                editable: false
                name: modelData.name
                active: root.chosen.monitor === modelData.name && root.isChosen("run", "monitors")
                opacity: modelData.dormant ? 0.6 : 1
                onTapped: root.itemChosen({ kind: "section", tab: "run", tool: "monitors", monitor: modelData.name })
            }
        }
    }
    TreeHeader {
        Layout.fillWidth: true
        label: qsTr("Run")
        summary: Simulation.running ? qsTr("Running, time %1").arg(Number(Simulation.currentTime).toPrecision(5))
                 : Simulation.state === "idle" ? (Simulation.hasResults ? qsTr("Has results") : qsTr("Not run"))
                 : Simulation.state
        iconSource: "../icons/tool-run.svg"
        expandable: false
        selected: root.isChosen("run", "run")
        onTapped: root.itemChosen(root.section("run", "run"))
    }
}
