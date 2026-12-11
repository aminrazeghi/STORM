import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// The kinds of monitor to add, by what they watch: each with what it records, or why
// this solver or OpenFOAM cannot record it
Popup {
    id: root

    // The region view's addons
    property var addons: ({})
    signal chosen(string addon)

    readonly property var groups: [
        { id: "solution", label: qsTr("Solution") },
        { id: "points", label: qsTr("At points") },
        { id: "patches", label: qsTr("On patches") },
        { id: "forces", label: qsTr("Forces") },
        { id: "fields", label: qsTr("Over the domain") },
        { id: "walls", label: qsTr("At walls") },
        { id: "heat", label: qsTr("Heat transfer") },
        { id: "averages", label: qsTr("Time averages") }
    ]
    // Headers and kinds, in the groups' order
    readonly property var entries: {
        const list = []
        // A kind that cannot be added where another of its name can stands aside, as the
        // forces of one fluid do for a mixture's
        const offered = {}
        for (const id in addons) {
            if (addons[id].category === "monitor" && addons[id].available)
                offered[addons[id].label] = true
        }
        for (const group of groups) {
            const kinds = []
            if (group.id === "solution")
                kinds.push({ residuals: true, label: qsTr("Solver residuals"), enabled: false,
                             note: qsTr("Always recorded: the first graph."),
                             about: qsTr("Each equation's initial residual every iteration or time step.") })
            for (const id in addons) {
                const addon = addons[id]
                if (addon.category !== "monitor" || (addon.monitor || {}).group !== group.id)
                    continue
                if (!addon.available && offered[addon.label])
                    continue
                const added = addon.multiplicity === "single" && ((addon.instances || []).length > 0 || (addon.dormant || []).length > 0)
                kinds.push({ addon: id, label: addon.label, about: (addon.monitor || {}).about || "",
                             enabled: addon.available && !added,
                             note: !addon.available ? qsTr("Not available: %1").arg(addon.reason) : added ? qsTr("Already added.") : "" })
            }
            if (kinds.length === 0)
                continue
            kinds.sort(function(a, b) { return a.residuals ? -1 : b.residuals ? 1 : a.label.localeCompare(b.label) })
            list.push({ header: true, label: group.label })
            for (const kind of kinds)
                list.push(kind)
        }
        return list
    }

    // As tall as the window leaves below where it opens
    property real room: 400
    onAboutToShow: room = parent ? parent.Window.height - parent.mapToItem(null, 0, 0).y - y - 12 : 400
    width: 340
    height: Math.min(content.implicitHeight + topPadding + bottomPadding, Math.max(160, room))
    padding: 6
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle { color: Style.panelColor; border.color: Style.handleColor; radius: 6 }

    contentItem: ScrollView {
        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            id: content
            width: parent.width
            spacing: 2

            Repeater {
                model: root.entries
                ColumnLayout {
                    id: entry
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    Label {
                        visible: entry.modelData.header === true
                        topPadding: 6
                        leftPadding: 4
                        text: entry.modelData.label
                        font.pixelSize: 10
                        font.bold: true
                        color: Style.mutedText
                    }
                    MonitorTypeRow {
                        Layout.fillWidth: true
                        visible: entry.modelData.header !== true
                        kind: entry.modelData
                        onChosen: {
                            root.close()
                            root.chosen(entry.modelData.addon)
                        }
                    }
                }
            }
        }
    }
}
