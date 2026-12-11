import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import Results
import "."

// The Postprocessing tab's items in the project tree: the patches' field, isosurfaces, the
// contour plane, and streamlines, each opening its section, with its visibility
ColumnLayout {
    id: root

    property var chosen: ({})
    signal itemChosen(var item)

    property bool open: true
    readonly property var settings: ResultsSettings
    // A field's symbol, Solid, or Phases (each cell's main phase)
    function named(field) {
        return field === ":solid" ? qsTr("solid colour") : field === ":phases" ? qsTr("phases") : PhysicsSetup.symbol(field)
    }
    readonly property var items: [
        { tool: "fields", badge: "FIELD", label: qsTr("Patches: %1").arg(named(settings.field)),
          shown: settings.surfaceOn, toggle: function(on) { settings.surfaceOn = on } },
        { tool: "isosurfaces", badge: "ISO",
          label: settings.isoValues.length === 0 ? qsTr("Isosurfaces: no values")
                 : qsTr("Isosurfaces of %1, %n value(s)", "", settings.isoValues.length).arg(PhysicsSetup.symbol(settings.isoField)),
          shown: settings.isoOn, toggle: function(on) { settings.isoOn = on } },
        { tool: "contour", badge: "PLANE", label: qsTr("Contour: %1").arg(named(settings.contourField)),
          shown: settings.contourOn, toggle: function(on) { settings.contourOn = on } },
        { tool: "streamlines", badge: "LINES", label: qsTr("Streamlines: %1").arg(named(settings.streamlinesField)),
          shown: settings.streamlinesOn, toggle: function(on) { settings.streamlinesOn = on } }
    ]
    function isChosen(tool) { return chosen.kind === "section" && chosen.tab === "results" && chosen.tool === tool }
    function choose(tool) { itemChosen({ kind: "section", tab: "results", tool: tool }) }

    spacing: 0
    visible: PhysicsSetup.hasSolver

    TreeHeader {
        Layout.fillWidth: true
        label: qsTr("Postprocessing")
        summary: !Results.hasResults ? qsTr("No results yet")
                 : root.settings.time !== "" ? qsTr("Time %1").arg(root.settings.time)
                 : qsTr("Latest time, %1").arg(Results.times[Results.times.length - 1])
        iconSource: "../icons/tool-fields.svg"
        expanded: root.open
        selected: root.isChosen("fields")
        onToggled: root.open = !root.open
        onTapped: root.choose("fields")
    }
    Column {
        Layout.fillWidth: true
        visible: root.open
        Repeater {
            model: root.items
            PatchTableRow {
                id: row
                required property var modelData
                width: parent.width
                indent: 30
                badge: modelData.badge
                editable: false
                name: modelData.label
                active: root.isChosen(modelData.tool)
                onTapped: root.choose(modelData.tool)

                EyeToggle {
                    shown: row.modelData.shown
                    onSwitched: function(shown) { row.modelData.toggle(shown) }
                }
            }
        }
    }
}
