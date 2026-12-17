import QtQuick
import QtQuick.Controls
import "."

// A cell of the Parameters window's table: flat until hovered or edited, committed as it
// is left or on Enter, Esc going back to what it was. With completes, the parameters'
// names and the functions are offered as a name is typed.
TextField {
    id: root

    // What the cell shows while it is not being edited
    property string value: ""
    property bool monospace: false
    property bool completes: false
    property bool invalid: false
    property string placeholder: ""
    property string committedText: ""
    signal committed(string text)

    // Follows value, without a binding that typing would break
    onValueChanged: if (!activeFocus) text = value
    Component.onCompleted: text = value
    placeholderText: placeholder
    placeholderTextColor: Style.mutedText
    color: invalid ? Style.errorColor : Style.white
    font.pixelSize: 11
    font.family: monospace ? "monospace" : Qt.application.font.family
    implicitHeight: 24
    leftPadding: 5
    rightPadding: 5
    topPadding: 2
    bottomPadding: 2
    selectByMouse: true
    background: Rectangle {
        radius: 3
        color: root.activeFocus ? Style.fieldColor : "transparent"
        border.color: root.activeFocus ? Style.highlightColor : (root.hovered ? Style.handleColor : "transparent")
    }

    onActiveFocusChanged: {
        if (activeFocus)
            committedText = text
        else
            text = value
    }
    onTextEdited: if (completes) completer.update()
    Keys.onPressed: function(event) {
        if (completer.handleKey(event)) {
            event.accepted = true
        } else if (event.key === Qt.Key_Escape) {
            text = committedText
            focus = false
            event.accepted = true
        }
    }
    onEditingFinished: {
        completer.close()
        if (text !== committedText) {
            committedText = text
            committed(text.trim())
        }
    }

    ExpressionCompleter { id: completer; field: root }
}
