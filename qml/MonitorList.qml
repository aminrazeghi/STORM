import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Monitors
import PhysicsSetup
import "."

// The Run tab's Monitors: adding a monitor by what it watches, and each monitor with its
// settings. Their graphs are in the panel on the right.
ColumnLayout {
    id: root

    // PhysicsSetup.regionView()
    property var view: ({})
    property bool graphsShown: true
    // The monitor chosen in the project tree, unfolded
    property string focusName: ""
    signal graphsToggled()

    readonly property var addons: view.addons || ({})
    // Every name a function object of controlDict has, which a new one must not take
    readonly property var takenNames: {
        const names = ["residuals"]
        for (const id in addons) {
            for (const instance of (addons[id].instances || []))
                names.push(instance.item)
            for (const name of (addons[id].dormant || []))
                names.push(name)
        }
        return names
    }
    // Each monitor in the graphs' order, with its addon and instance (null when dormant)
    readonly property var entries: {
        const list = []
        for (const name of Monitors.names) {
            const addonId = Monitors.monitor(name).addon
            const addon = addons[addonId]
            if (!addon)
                continue
            list.push({ name: name, addon: addon,
                        instance: (addon.instances || []).find(function(instance) { return instance.item === name }) || null })
        }
        return list
    }
    property string pendingAddon: ""
    property var expanded: ({})
    onFocusNameChanged: if (focusName !== "") setExpanded(focusName, true)

    function setExpanded(name, open) {
        const copy = Object.assign({}, expanded)
        copy[name] = open
        expanded = copy
    }
    // outletUniformity1, uniformity2, ...: the kind's name, numbered
    function uniqueName(addonId) {
        for (let i = 1; ; ++i) {
            const name = addonId + i
            if (takenNames.indexOf(name) < 0)
                return name
        }
    }
    readonly property string nameProblem: {
        const name = nameField.text
        if (!/^[A-Za-z_][A-Za-z0-9_]*$/.test(name))
            return qsTr("A name is a letter or _, then letters, digits, or _.")
        if (takenNames.indexOf(name) >= 0)
            return qsTr("Another monitor or function object is named %1.").arg(name)
        return ""
    }
    function add(addonId, name) {
        if (PhysicsSetup.addItem(addons[addonId].collection, name))
            setExpanded(name, true)
        pendingAddon = ""
    }

    spacing: 6

    SectionTitle { title: qsTr("Monitors") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("OpenFOAM records each monitor as the solver runs, in postProcessing/<name>/. Their graphs are in the panel on the right. What can be added depends on the solver and on %1.")
              .arg(PhysicsSetup.openFoamRelease)
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        AppButton {
            id: addButton
            Layout.fillWidth: true
            primary: true
            text: qsTr("Add Monitor…")
            onClicked: typeMenu.open()
            MonitorTypeMenu {
                id: typeMenu
                y: addButton.height + 2
                addons: root.addons
                onChosen: function(addonId) {
                    if (root.addons[addonId].multiplicity === "single") {
                        root.add(addonId, addonId)
                        return
                    }
                    root.pendingAddon = addonId
                    nameField.text = root.uniqueName(addonId)
                    nameField.forceActiveFocus()
                    nameField.selectAll()
                }
            }
        }
        AppButton {
            text: root.graphsShown ? qsTr("Hide Graphs") : qsTr("Show Graphs")
            onClicked: root.graphsToggled()
        }
    }

    // Naming a new monitor
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.pendingAddon !== ""
        spacing: 4
        Label {
            text: qsTr("New %1").arg(root.pendingAddon !== "" ? root.addons[root.pendingAddon].label : "")
            font.pixelSize: 11
            font.bold: true
            color: Style.white
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            TextField {
                id: nameField
                Layout.fillWidth: true
                font.pixelSize: 11
                placeholderText: qsTr("Name")
                onAccepted: if (root.nameProblem === "") root.add(root.pendingAddon, text)
                Keys.onEscapePressed: root.pendingAddon = ""
            }
            AppButton {
                text: qsTr("Add")
                enabled: root.nameProblem === ""
                onClicked: root.add(root.pendingAddon, nameField.text)
            }
            AppButton {
                text: qsTr("Cancel")
                onClicked: root.pendingAddon = ""
            }
        }
        Label {
            Layout.fillWidth: true
            visible: root.nameProblem !== "" && nameField.text !== ""
            wrapMode: Text.Wrap
            font.pixelSize: 10
            color: Style.errorColor
            text: root.nameProblem
        }
    }

    Label {
        Layout.fillWidth: true
        visible: root.entries.length === 0
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.mutedText
        text: qsTr("No monitors yet: the residuals are always recorded. Add one to follow a value as the solver runs, such as a flow rate or the uniformity at an outlet.")
    }
    Repeater {
        model: root.entries
        MonitorCard {
            required property var modelData
            Layout.fillWidth: true
            name: modelData.name
            addon: modelData.addon
            instance: modelData.instance
            expanded: root.expanded[modelData.name] === true
            onToggled: root.setExpanded(modelData.name, !expanded)
        }
    }
}
