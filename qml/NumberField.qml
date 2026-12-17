import QtQuick
import QtQuick.Controls
import PhysicsSetup
import "."

// Compact numeric input. Shows a rounded value, and reports a new one only when
// the user changed the text, so a value is never replaced by its rounded display.
//
// It also takes an expression of the project's parameters, such as 2*Uin, typed or chosen
// from the arrow at its right (ParameterButton). With path set (a setting's scope path, or
// a meshing group, and pointer to its number inside the value), the setting is given by the
// expression and follows its parameters (PhysicsSetup.setValueExpression); it shows its
// value in blue, the expression while edited. Without a path the expression is worked out
// once and its value reported, with its text in expressionEdited for a user that keeps it.
TextField {
    id: root

    property double value: 0
    property bool integer: false
    property int minimum: 1
    // A negative value shows as blank, which an empty field sets back to -1: cfMesh's
    // default for a count
    property bool blankIfNegative: false
    // Not set: shows nothing until it is given a number
    property bool blank: false
    // The setting this number is of, for expressions it follows; empty for a number alone
    property string path: ""
    property string pointer: ""
    // The setting's unit, for a parameter made of it
    property string unit: ""
    // The setting's whole value as shown, JSON text, for one at its default
    property string currentJson: ""
    property string hint: ""
    // False for a number alone, with no arrow: a process count
    property bool evaluates: true
    // Without a path: whether the user of this field keeps the expression, and the one kept
    property bool keepsExpression: false
    property string keptExpression: ""
    signal edited(double value)
    signal expressionEdited(string text)

    readonly property bool takesExpressions: path !== "" || evaluates
    readonly property bool follows: path !== "" || keepsExpression
    readonly property string settingUnit: unit !== "" ? unit : path !== "" ? PhysicsSetup.settingUnit(path, pointer) : ""
    // {expression, value, error, unitWarning} of this number, or null
    readonly property var expression: {
        if (path !== "") {
            const found = PhysicsSetup.expressionRevision >= 0 ? PhysicsSetup.expressionAt(path, pointer) : undefined
            return found ? found : null
        }
        if (keptExpression !== "" && PhysicsSetup.expressionRevision >= 0)
            return Object.assign({ expression: keptExpression }, PhysicsSetup.evaluate(keptExpression))
        return null
    }
    readonly property string warning: expression && expression.unitWarning ? expression.unitWarning : ""
    property string problem: ""
    // Typing an expression was asked for: what one is shows until something is typed
    property bool prompting: false
    // Typed into since it last showed its value: only then is what it holds taken
    property bool typedInto: false

    // A number without the digits that do not fit; small and large ones in exponent form,
    // 1.48e-5
    function compact(number) {
        const magnitude = Math.abs(number)
        if (magnitude !== 0 && (magnitude < 1e-3 || magnitude >= 1e7))
            return Number(number.toPrecision(7)).toExponential().replace("e+", "e")
        return String(Number(number.toPrecision(7)))
    }
    function format(number) {
        if (blankIfNegative && number < 0)
            return ""
        return integer ? String(number) : compact(number)
    }
    // An expression without the round() a whole number's is kept in: 10*N of round(10*N)
    function plain(text) {
        if (!integer || !text.startsWith("round(") || !text.endsWith(")"))
            return text
        const inside = text.slice(6, -1)
        let depth = 0
        for (const c of inside) {
            depth += c === "(" ? 1 : c === ")" ? -1 : 0
            if (depth < 0)
                return text
        }
        return inside
    }
    // Given by an expression: its value, and the expression while it is edited
    function shown() {
        if (expression)
            return activeFocus || expression.error ? plain(expression.expression) : format(Number(expression.value))
        return blank ? "" : format(value)
    }
    function isNumberText(text) { return /^\s*[-+]?(\d+\.?\d*|\.\d+)([eE][-+]?\d+)?\s*$/.test(text) }
    function numberProblem(number) {
        if (!integer)
            return ""
        if (Math.abs(number - Math.round(number)) > 1e-9 * Math.max(1, Math.abs(number)))
            return qsTr("A whole number is needed, and this is %1").arg(compact(number))
        return number < minimum ? qsTr("At least %1 is needed, and this is %2").arg(minimum).arg(compact(number)) : ""
    }
    readonly property string shownJson: currentJson !== "" ? currentJson
                                        : pointer === "" || path.startsWith("mesh/") ? JSON.stringify(value) : ""

    // A number, an expression, or a parameter's name becomes the number
    function take(given) {
        const typed = given.trim()
        const isNumber = isNumberText(typed)
        problem = isNumber ? numberProblem(Number(typed)) : ""
        if (problem !== "")
            return
        // Its value again first: storing can rebuild the panel, and this field with it
        if (!activeFocus)
            showValue()
        let refused = ""
        if (path !== "" && (!isNumber || expression)) {
            refused = PhysicsSetup.setValueExpression(path, pointer, typed, shownJson, integer, integer ? minimum : -1e300)
        } else if (isNumber) {
            expressionEdited("")
            edited(Number(typed))
        } else {
            const result = PhysicsSetup.evaluate(typed)
            refused = result.error || numberProblem(Number(result.value))
            if (refused === "") {
                expressionEdited(typed)
                edited(integer ? Math.round(result.value) : result.value)
            }
        }
        if (refused !== "") {
            text = typed
            problem = refused
        }
    }
    function showValue() {
        text = Qt.binding(shown)
        cursorPosition = 0
    }
    function useConstant() {
        if (expression)
            take(format(expression.value !== undefined ? Number(expression.value) : value) === "" ? "0"
                 : String(expression.value !== undefined ? expression.value : value))
    }
    function beginExpression() {
        forceActiveFocus()
        selectAll()
        prompting = true
    }
    function makeParameter() {
        problem = PhysicsSetup.makeParameter(PhysicsSetup.suggestParameterName(path, pointer), path, pointer, settingUnit, shownJson, integer)
    }
    function showParameters() { ApplicationWindow.window.runAction("parameters") }

    text: shown()
    inputMethodHints: takesExpressions ? Qt.ImhNone : (integer ? Qt.ImhDigitsOnly : Qt.ImhFormattedNumbersOnly)
    color: problem !== "" || (expression && expression.error) ? Style.errorColor
           : warning !== "" && !activeFocus ? Style.warningColor
           : expression && !activeFocus ? Style.lightBlue
           : (takesExpressions || acceptableInput || (blankIfNegative && text === "")) ? Style.white : Style.errorColor
    font.pixelSize: 11
    font.family: expression && activeFocus ? "monospace" : Qt.application.font.family
    implicitHeight: 26
    leftPadding: 5
    rightPadding: takesExpressions ? 13 : 6
    topPadding: 2
    bottomPadding: 2
    selectByMouse: true
    validator: takesExpressions ? null : (integer ? intValidator : doubleValidator)
    background: Rectangle {
        radius: 4
        color: Style.fieldColor
        border.color: root.activeFocus ? Style.highlightColor : (root.expression ? Style.lightBlue : Style.handleColor)
    }

    ToolTip.text: prompting ? qsTr("An expression of parameters and numbers, such as 2*Uin or sqrt(k)")
                  : problem !== "" ? problem
                  : expression ? (expression.error ? expression.error
                                 : "ƒ " + plain(expression.expression) + " = " + compact(Number(expression.value))
                                   + (settingUnit ? " " + settingUnit : "") + (warning ? "\n" + warning : "") + (hint ? "\n" + hint : ""))
                  : hint
    ToolTip.visible: (hovered || prompting) && ToolTip.text !== "" && !parameterButton.opened
                     && (!typedInto || prompting || problem !== "")
    ToolTip.delay: prompting ? 0 : 400

    // Read from its start while it is not being edited
    onTextChanged: if (!activeFocus) cursorPosition = 0
    Component.onCompleted: cursorPosition = 0
    onTextEdited: { problem = ""; prompting = false; typedInto = true; if (takesExpressions) completer.update() }
    Keys.onPressed: function(event) { if (completer.handleKey(event)) event.accepted = true }

    onEditingFinished: {
        completer.close()
        prompting = false
        if (!typedInto)
            return
        typedInto = false
        const typed = text.trim()
        if (blankIfNegative && typed === "") {
            if (value >= 0)
                edited(-1)
            return
        }
        if (typed === "" || typed === shown())
            return
        if (takesExpressions)
            take(typed)
        else if (isNumberText(typed))
            edited(Number(typed))
    }

    // Something unusable, like an empty field, goes back to the current value; a setting
    // given by an expression shows its value again once left, unless it was refused
    onActiveFocusChanged: {
        if (activeFocus) {
            if (expression)
                text = plain(expression.expression)
            return
        }
        prompting = false
        if (takesExpressions ? (problem === "" || text.trim() === "") : !acceptableInput) {
            problem = ""
            showValue()
        }
    }

    ParameterButton {
        id: parameterButton
        visible: root.takesExpressions
        field: root
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
    }
    TapHandler {
        enabled: root.takesExpressions
        acceptedButtons: Qt.RightButton
        onTapped: parameterButton.open()
    }

    ExpressionCompleter { id: completer; field: root }
    IntValidator { id: intValidator; bottom: root.minimum }
    DoubleValidator { id: doubleValidator; locale: "C" }
}
