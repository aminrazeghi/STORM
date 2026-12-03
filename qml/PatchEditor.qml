import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// The chosen boundary: its role, a preset that sets every field at once, and a tab for
// each group of fields it has (flow, turbulence, energy, phases, scalars), as the
// solver and its models give them: no Turbulence tab for laminar flow
ColumnLayout {
    id: root

    property var patch: ({})
    property var roles: []
    property var presets: []
    property var patchNames: []
    // The tab shown, kept from one patch to the next where it has it
    property string group: "flow"

    readonly property var groupLabels: ({ flow: qsTr("Flow"), turbulence: qsTr("Turbulence"), energy: qsTr("Energy"),
                                          phases: qsTr("Phases"), scalars: qsTr("Scalars") })
    readonly property var groups: {
        const present = (patch.conditions || []).map(function(condition) { return condition.group })
        return ["flow", "turbulence", "energy", "phases", "scalars"].filter(function(id) { return present.indexOf(id) >= 0 })
    }
    readonly property string shownGroup: groups.indexOf(group) >= 0 ? group : (groups.length > 0 ? groups[0] : "")
    readonly property var rolePresets: presets.filter(function(preset) { return preset.role === patch.role })
    readonly property bool constraint: ["empty", "symmetry", "symmetryPlane", "wedge", "cyclic"].indexOf(patch.role) >= 0
    property bool presetOpen: false
    readonly property var shownConditions: constraint ? [] : (patch.conditions || []).filter(function(condition) { return condition.group === root.shownGroup })
    readonly property var derivedConditions: shownConditions.filter(function(condition) { return condition.derived })

    spacing: 6

    RowLayout {
        Layout.fillWidth: true
        Text { Layout.fillWidth: true; text: root.patch.name || ""; color: Style.accentText; font.pixelSize: 13; font.bold: true; elide: Text.ElideRight }
        ToolButton {
            visible: root.rolePresets.length > 0
            text: root.presetOpen ? qsTr("Hide preset") : qsTr("Preset…")
            font.pixelSize: 11
            onClicked: root.presetOpen = !root.presetOpen
        }
    }
    ChoiceSettingRow {
        Layout.fillWidth: true
        // An interface's role is the mesh's: the faces two regions share
        visible: root.patch.role !== "interface"
        label: qsTr("Role")
        hint: qsTr("What the patch is: an inlet, an outlet, a wall, an opening, or a constraint such as empty or symmetry")
        value: root.patch.role || ""
        choices: root.roles
        emptyLabel: qsTr("Not set")
        onEdited: function(role) { PhysicsSetup.setValueJson(root.patch.path + "/role", role === "" ? "" : JSON.stringify(role)) }
    }
    PresetForm {
        Layout.fillWidth: true
        visible: root.presetOpen && root.rolePresets.length > 0
        patchPath: root.patch.path || ""
        presets: root.rolePresets
        current: root.patch.preset || ""
    }
    Label {
        Layout.fillWidth: true
        visible: root.constraint
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("A %1 patch takes the %1 condition for every field.").arg(root.patch.role || "")
    }
    Label {
        Layout.fillWidth: true
        visible: root.patch.role === "interface"
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Faces this region shares with another: the temperature is coupled to the other region's, and every other field takes a wall's condition.")
    }
    Label {
        Layout.fillWidth: true
        visible: (root.patch.role || "") === ""
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.warningColor
        text: qsTr("Choose a role: it decides which conditions the fields may take.")
    }

    TabBar {
        id: tabs
        background: Rectangle { color: "transparent"; Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.handleColor } }
        Layout.fillWidth: true
        Layout.topMargin: 4
        visible: !root.constraint && root.groups.length > 0
        currentIndex: Math.max(0, root.groups.indexOf(root.shownGroup))
        Repeater {
            model: root.groups
            TabButton {
                id: tab
                required property string modelData
                readonly property bool shown: modelData === root.shownGroup
                text: root.groupLabels[modelData] || modelData
                font.pixelSize: 11
                width: implicitWidth + 12
                onClicked: root.group = modelData
                contentItem: Text {
                    text: tab.text
                    font: tab.font
                    horizontalAlignment: Text.AlignHCenter
                    color: tab.shown ? Style.accentText : Style.textColor
                }
                background: Rectangle {
                    color: tab.shown ? Style.accentBackground : "transparent"
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 2; color: tab.shown ? Style.highlightColor : "transparent" }
                }
            }
        }
    }
    Repeater {
        model: root.shownConditions.filter(function(condition) { return !condition.derived })
        BcFieldEditor {
            required property var modelData
            Layout.fillWidth: true
            Layout.topMargin: 6
            condition: modelData
            patchNames: root.patchNames
        }
    }
    // Fields computed from the others, such as νt from k and ω: their conditions follow
    // the model, so they are out of the way
    AdvancedSection {
        Layout.topMargin: 6
        visible: root.derivedConditions.length > 0
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 10
            color: Style.mutedText
            text: qsTr("Computed from the fields above; the default follows the turbulence model.")
        }
        Repeater {
            model: root.derivedConditions
            BcFieldEditor {
                required property var modelData
                Layout.fillWidth: true
                condition: modelData
                patchNames: root.patchNames
            }
        }
    }
}
