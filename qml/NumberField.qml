import QtQuick
import QtQuick.Controls
import "."

// Compact numeric input. Shows a rounded value, and reports a new one only when
// the user changed the text, so a value is never replaced by its rounded display.
TextField {
    id: root

    property double value: 0
    property bool integer: false
    property int minimum: 1
    signal edited(double value)

    function format(number) {
        return integer ? String(number) : String(Number(number.toPrecision(7)))
    }

    text: format(value)
    inputMethodHints: integer ? Qt.ImhDigitsOnly : Qt.ImhFormattedNumbersOnly
    color: acceptableInput ? Style.white : Style.errorColor
    font.pixelSize: 11
    implicitHeight: 26
    leftPadding: 6
    rightPadding: 6
    topPadding: 2
    bottomPadding: 2
    selectByMouse: true
    validator: integer ? intValidator : doubleValidator
    background: Rectangle { radius: 4; color: Style.fieldColor; border.color: root.activeFocus ? Style.highlightColor : Style.handleColor }

    onEditingFinished: {
        if (text !== format(value))
            edited(Number(text))
    }

    // Something unusable, like an empty field, goes back to the current value
    onActiveFocusChanged: {
        if (!activeFocus && !acceptableInput)
            text = Qt.binding(function() { return format(value) })
    }

    IntValidator { id: intValidator; bottom: root.minimum }
    DoubleValidator { id: doubleValidator; locale: "C" }
}
