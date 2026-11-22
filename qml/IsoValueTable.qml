import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// The values of the isosurfaces as a table: one row each, edited in place, removed by its
// ✕, and a row added at the end
ColumnLayout {
    id: root

    property var values: []
    // The value a new row starts with
    property double next: 0
    signal edited(var values)

    function replaced(index, value) {
        const list = root.values.slice()
        list[index] = value
        return list
    }

    spacing: 0

    RowLayout {
        Layout.fillWidth: true
        Layout.bottomMargin: 2
        Label { Layout.preferredWidth: 22; text: "#"; font.pixelSize: 10; color: Style.mutedText }
        Label { Layout.fillWidth: true; text: qsTr("Value"); font.pixelSize: 10; color: Style.mutedText }
    }
    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }
    Repeater {
        model: root.values.length
        RowLayout {
            id: row
            required property int index
            Layout.fillWidth: true
            Layout.topMargin: 2
            spacing: 4
            Label { Layout.preferredWidth: 22; text: row.index + 1; font.pixelSize: 11; color: Style.textColor }
            NumberField {
                Layout.fillWidth: true
                value: root.values[row.index]
                onEdited: function(number) { root.edited(root.replaced(row.index, number)) }
            }
            ToolButton {
                implicitWidth: 22
                implicitHeight: 22
                ToolTip.text: qsTr("Remove this value")
                ToolTip.visible: hovered
                ToolTip.delay: 400
                onClicked: {
                    const list = root.values.slice()
                    list.splice(row.index, 1)
                    root.edited(list)
                }
                contentItem: Text { text: "✕"; font.pixelSize: 11; color: Style.errorColor; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
            }
        }
    }
    Label {
        Layout.fillWidth: true
        Layout.topMargin: 4
        visible: root.values.length === 0
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("No values yet: add one, or fill the range.")
    }
    AppButton {
        Layout.fillWidth: true
        Layout.topMargin: 4
        implicitHeight: 24
        font.pixelSize: 10
        text: qsTr("Add Value")
        onClicked: root.edited(root.values.concat([root.next]))
    }
}
