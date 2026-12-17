import QtQuick
import QtQuick.Controls
import "."

// The small arrow at the right of a number field: it opens the choices of how the number
// is given, a constant, an expression, or one of the project's parameters (ParameterMenu).
// Blue with ƒ beside it while the number is given by an expression.
Item {
    id: root

    // The NumberField; a var, as that type uses this one
    required property var field
    readonly property bool opened: menuLoader.item !== null && menuLoader.item.visible

    implicitWidth: 13

    function open() {
        menuLoader.active = true
        menuLoader.item.popup(field, 0, field.height + 2)
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 2
        anchors.leftMargin: 0
        radius: 3
        color: area.containsMouse || root.opened ? Style.hoverColor : "transparent"
    }
    Text {
        anchors.centerIn: parent
        text: "▾"
        font.pixelSize: 10
        color: root.field.expression && root.field.expression.error ? Style.errorColor
               : root.field.expression || area.containsMouse || root.opened ? Style.lightBlue : Style.textColor
    }
    // Takes the press, so the field neither gains the focus nor moves its cursor
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.open()
    }
    Loader {
        id: menuLoader
        active: false
        sourceComponent: ParameterMenu { field: root.field }
    }
}
