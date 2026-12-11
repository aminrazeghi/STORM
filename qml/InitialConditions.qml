import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import Simulation
import "."

// Each field's uniform starting value, and, for a solver that initialises with
// setFields, regions of the domain given other values, such as a column of water
ColumnLayout {
    id: root

    property var view: ({})
    // The 3D view, and whether this section shows, for drawing the regions in it
    property var viewport: null
    property bool shown: false
    property var meshBounds: [0, 1, 0, 1, 0, 1]
    // A round length about a hundredth of the mesh's diagonal: what dragging a region and a
    // new region's numbers land on (1 mm for a mesh 0.2 m across)
    readonly property real step: {
        const b = meshBounds
        const diagonal = Math.sqrt(Math.pow(b[1] - b[0], 2) + Math.pow(b[3] - b[2], 2) + Math.pow(b[5] - b[4], 2))
        return diagonal > 0 ? Math.pow(10, Math.floor(Math.log10(diagonal / 100))) : 0
    }
    // The region whose arrows show in the view
    property string chosenRegion: ""
    readonly property bool usesSetFields: view.initializationTool === "setFields"
    // Against gravity: a new level's up
    readonly property var up: {
        const g = (view.options || []).find(function(option) { return option.module === "gravity" && option.key === "g" })
        const v = g && g.value && g.value.length === 3 ? g.value : [0, 0, -9.81]
        const length = Math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
        return length > 0 ? [-v[0] / length, -v[1] / length, -v[2] / length] : [0, 0, 1]
    }
    readonly property string itemsPath: (view.path || "") + "/initialization"

    spacing: 6

    SectionTitle { title: qsTr("Initial values") }
    Repeater {
        // Not a field computed from others, nor one the solver starts from another (p_rgh)
        model: (root.view.fields || []).filter(function(field) { return !field.derived && !field.initialFrom })
        ParameterField {
            required property var modelData
            Layout.fillWidth: true
            spec: ({ key: modelData.name, label: modelData.symbol, unit: modelData.unit, type: "fieldValue",
                     value: modelData.value, path: modelData.path })
            fieldKind: modelData.kind
        }
    }

    // Volume of fluid: which fractions are solved, from the phases
    readonly property var fractions: (root.view.fields || []).filter(function(field) { return field.name.indexOf("alpha.") === 0 })
    Label {
        Layout.fillWidth: true
        visible: root.fractions.length > 0
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: root.fractions.length === 1
              ? qsTr("%1 is the first phase's fraction, from 0 to 1; the other phase fills the rest. Phases' order: Physics → Phases.").arg(PhysicsSetup.symbol(root.fractions[0].name))
              : qsTr("Each phase's fraction, from 0 to 1; they must sum to 1, here and in each region below.")
    }

    // potentialFoam before the solver, for a solver it fits (simpleFoam and the transient
    // incompressible ones)
    readonly property var flowInit: view.flowInitialization || ({})
    readonly property bool offersFlowInit: flowInit.solver !== undefined
    SectionTitle { title: qsTr("Potential flow"); visible: root.offersFlowInit; Layout.topMargin: 6 }
    AppCheckBox {
        Layout.fillWidth: true
        visible: root.offersFlowInit
        text: qsTr("Start from potential flow (%1)").arg(root.flowInit.solver || "")
        checked: root.flowInit.value === true
        onToggled: PhysicsSetup.setValueJson(root.flowInit.path, checked ? "true" : "null")
    }
    Label {
        Layout.fillWidth: true
        visible: root.offersFlowInit
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("Before the solver, potentialFoam replaces the starting U with an inviscid flow that already meets the inlets and outlets, so the run starts near a solution instead of from the uniform value above. Each run from the start does it again; the fields above stay as written, in 0.orig.")
    }
    ParameterField {
        Layout.fillWidth: true
        visible: root.offersFlowInit && root.flowInit.value === true
        spec: root.flowInit.correctors || ({})
    }

    SectionTitle { title: qsTr("Regions set differently"); visible: root.usesSetFields; Layout.topMargin: 6 }
    Label {
        Layout.fillWidth: true
        visible: root.usesSetFields
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("setFields gives the cells in each region other values before the run.")
    }
    Label {
        Layout.fillWidth: true
        visible: root.usesSetFields && (root.view.initialization || []).length > 0
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("The regions show in the view, with the mesh faded. Drag the chosen one's arrows: coloured ones move it along x, y, or z, orange ones resize it, and yellow ones move an STL's outside point.")
    }
    RegionGizmo {
        viewport: root.viewport
        active: root.shown && root.usesSetFields
        items: root.view.initialization || []
        chosen: root.chosenRegion
        step: root.step
    }
    Repeater {
        id: regionEditors
        model: root.usesSetFields ? (root.view.initialization || []) : []
        InitializationItemEditor {
            required property var modelData
            required property int index
            Layout.fillWidth: true
            // The first with a shape when none is chosen, as the view shows
            chosen: {
                const items = root.view.initialization || []
                const named = items.find(function(candidate) { return candidate.name === root.chosenRegion && candidate.selector && candidate.selector.type })
                const first = items.find(function(candidate) { return candidate.selector && candidate.selector.type })
                const target = named || first
                return target !== undefined && target.name === modelData.name
            }
            onChooseRequested: root.chosenRegion = modelData.name
            bounds: root.meshBounds
            step: root.step
            up: root.up
            item: modelData
            itemsPath: root.itemsPath
            fieldNames: (root.view.fields || []).map(function(field) { return field.name })
            fields: root.view.fields || []
        }
    }
    AppButton {
        Layout.fillWidth: true
        visible: root.usesSetFields
        text: Simulation.running ? qsTr("Running…") : qsTr("Preview Starting Fields")
        enabled: !Simulation.running
        onClicked: Simulation.initialize()
    }
    Label {
        Layout.fillWidth: true
        visible: root.usesSetFields
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("Writes the case and runs setFields only, then shows time 0 in Postprocessing: each cell's phase, the interfaces between them, and each phase's volume.")
    }
    RowLayout {
        Layout.fillWidth: true
        visible: root.usesSetFields
        TextField { id: itemName; Layout.fillWidth: true; placeholderText: qsTr("Region name, e.g. waterColumn"); font.pixelSize: 11 }
        AppButton {
            text: qsTr("Add")
            enabled: /^[A-Za-z_][A-Za-z0-9_]*$/.test(itemName.text)
            onClicked: { PhysicsSetup.addItem(root.itemsPath, itemName.text); root.chosenRegion = itemName.text; itemName.text = "" }
        }
    }
}
