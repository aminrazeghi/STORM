import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// All, None, and Invert for a list of ticks, and any more choices given as {id, label}
RowLayout {
    id: root

    property var extra: []
    signal chosen(string mode)

    spacing: 4
    Repeater {
        model: [{ id: "all", label: qsTr("All") }, { id: "none", label: qsTr("None") }, { id: "invert", label: qsTr("Invert") }].concat(root.extra)
        AppButton {
            required property var modelData
            implicitHeight: 24
            font.pixelSize: 11
            text: modelData.label
            onClicked: root.chosen(modelData.id)
        }
    }
    Item { Layout.fillWidth: true }
}
