import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// Every instance of one addon of the region, such as its heat sources, and adding another
ColumnLayout {
    id: root

    // PhysicsSetup.regionView(), and the addon's id in its addons
    property var view: ({})
    property string addonId: ""
    property string title: ""
    property string addText: ""
    property string emptyText: ""
    // A new instance's name, numbered from the second on
    property string baseName: addonId

    readonly property var addon: (view.addons || {})[addonId] || ({})
    readonly property var instances: addon.instances || []
    readonly property var dormant: addon.dormant || []
    function add() {
        // Unique among every addon of the region: a zone or a function object takes the name
        const taken = []
        for (const id in (view.addons || {})) {
            for (const instance of (view.addons[id].instances || []))
                taken.push(instance.item)
            for (const name of (view.addons[id].dormant || []))
                taken.push(name)
        }
        let name = baseName
        for (let i = 2; taken.indexOf(name) >= 0; ++i)
            name = baseName + i
        PhysicsSetup.addItem(addon.collection, name)
    }

    spacing: 6

    SectionTitle { title: root.title }
    Label {
        Layout.fillWidth: true
        visible: text !== ""
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: root.addon.about || ""
    }
    Label {
        Layout.fillWidth: true
        visible: root.addon.available === false
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.warningColor
        text: root.dormant.length > 0 ? qsTr("Not written: %1 (%2 kept)").arg(root.addon.reason || "").arg(root.dormant.join(", "))
                                      : qsTr("Not here: %1").arg(root.addon.reason || "")
    }
    Label {
        Layout.fillWidth: true
        visible: root.addon.available === true && root.instances.length === 0
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.mutedText
        text: root.emptyText
    }
    Repeater {
        model: root.instances
        AddonCard {
            required property var modelData
            Layout.fillWidth: true
            addon: root.addon
            instance: modelData
        }
    }
    AppButton {
        Layout.fillWidth: true
        primary: true
        visible: root.addon.available === true
        text: root.addText
        onClicked: root.add()
    }
}
