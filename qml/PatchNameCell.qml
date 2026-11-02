import QtQuick
import QtQuick.Controls
import "."

// A name that a double click turns into a field. Enter or leaving the field renames,
// and Esc does not.
Item {
    id: root

    required property string name
    property bool italic: false
    property bool editable: true
    property color color: Style.white
    signal renamed(string newName)

    property bool editing: false
    implicitHeight: 24

    function finish(accept) {
        if (!editing)
            return
        editing = false
        const text = field.text.trim()
        if (accept && text !== "" && text !== name)
            renamed(text)
    }

    Text {
        anchors.fill: parent
        visible: !root.editing
        text: root.name
        font.pixelSize: 11
        font.italic: root.italic
        color: root.color
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
    TapHandler {
        enabled: !root.editing && root.editable
        gesturePolicy: TapHandler.DragThreshold
        onDoubleTapped: {
            field.text = root.name
            root.editing = true
            field.forceActiveFocus()
            field.selectAll()
        }
    }
    TextField {
        id: field
        anchors.fill: parent
        visible: root.editing
        font.pixelSize: 11
        color: Style.white
        leftPadding: 3
        rightPadding: 3
        topPadding: 1
        bottomPadding: 1
        background: Rectangle { color: Style.fieldColor; border.color: Style.highlightColor; radius: 2 }
        onAccepted: root.finish(true)
        onActiveFocusChanged: if (!activeFocus) root.finish(true)
        Keys.onEscapePressed: root.finish(false)
    }
}
