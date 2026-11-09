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
    // A negative value shows as blank, which an empty field sets back to -1: cfMesh's
    // default for a count
    property bool blankIfNegative: false
    signal edited(double value)

    function format(number) {
        if (blankIfNegative && number < 0)
            return ""
        if (integer)
            return String(number)
        // Small and large values in exponent form, which fits the field: 1.48e-5
        const magnitude = Math.abs(number)
        if (magnitude !== 0 && (magnitude < 1e-3 || magnitude >= 1e7))
            return Number(number.toPrecision(7)).toExponential().replace("e+", "e")
        return String(Number(number.toPrecision(7)))
    }

    text: format(value)
    inputMethodHints: integer ? Qt.ImhDigitsOnly : Qt.ImhFormattedNumbersOnly
    color: acceptableInput || (blankIfNegative && text === "") ? Style.white : Style.errorColor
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
        if (blankIfNegative && text.trim() === "") {
            if (value >= 0)
                edited(-1)
            return
        }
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
