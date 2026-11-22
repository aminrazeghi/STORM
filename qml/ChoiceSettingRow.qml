import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A labelled choice. With emptyLabel, the first entry stands for the empty value,
// which is the default.
RowLayout {
    id: root

    property string label: ""
    property string hint: ""
    property string value: ""
    property var choices: []
    // What each choice shows, if not the choice itself (ε for epsilon)
    property var labels: []
    property string emptyLabel: ""
    signal edited(string value)

    readonly property var options: emptyLabel !== "" ? [emptyLabel].concat(choices) : choices
    readonly property int chosen: options.indexOf(value === "" && emptyLabel !== "" ? emptyLabel : value)

    spacing: 4

    Label {
        Layout.fillWidth: true
        text: root.label
        font.pixelSize: 11
        color: Style.textColor
        elide: Text.ElideRight
    }
    ComboBox {
        id: box
        Layout.preferredWidth: 150
        font.pixelSize: 11
        model: root.labels.length === root.choices.length && root.labels.length > 0
               ? (root.emptyLabel !== "" ? [root.emptyLabel].concat(root.labels) : root.labels) : root.options
        ToolTip.text: root.hint
        ToolTip.visible: hovered && root.hint !== ""
        ToolTip.delay: 500
        currentIndex: root.chosen
        // A new list resets the box to its first entry: show the value again
        onModelChanged: currentIndex = Qt.binding(function() { return root.chosen })
        onActivated: function(index) {
            const text = root.options[index]
            root.edited(root.emptyLabel !== "" && index === 0 ? "" : text)
        }
    }
}
