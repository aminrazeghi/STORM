import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Some of the mesh's patches, such as those forces are summed over, or of the case's
// fields: a box each
ColumnLayout {
    id: root

    property string title: ""
    property var patchNames: []
    // What each shows, if not its name: a field's symbol
    property var labels: []
    property string emptyText: qsTr("The mesh has no patches yet.")
    property var chosen: []
    signal edited(var patches)

    spacing: 1

    Label { text: root.title; font.pixelSize: 11; color: Style.textColor }
    Label {
        visible: root.patchNames.length === 0
        text: root.emptyText
        font.pixelSize: 11
        color: Style.mutedText
    }
    Repeater {
        model: root.patchNames
        AppCheckBox {
            required property string modelData
            required property int index
            text: root.labels.length === root.patchNames.length ? root.labels[index] : modelData
            checked: root.chosen.indexOf(modelData) >= 0
            onToggled: {
                const others = root.chosen.filter(function(name) { return name !== modelData })
                root.edited(checked ? others.concat([modelData]) : others)
            }
        }
    }
}
