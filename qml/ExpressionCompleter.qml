import QtQuick
import QtQuick.Controls
import PhysicsSetup
import "."

// Names an expression can use, offered under a field as the name at its cursor is typed:
// the parameters, then the functions. Tab or Enter takes the one marked, ↑ and ↓ move,
// Esc closes. A name already whole (L, when log is also a name) marks none, so Enter
// takes the text as it is. The field calls update() as its text changes and handleKey() on its keys.
Popup {
    id: root

    required property TextField field
    property var words: []
    property int current: 0
    // The name being typed: where it starts in the text, and what of it there is
    property int start: 0
    property string typed: ""

    function update() {
        if (!field.activeFocus)
            return close()
        const before = field.text.slice(0, field.cursorPosition)
        const match = before.match(/[A-Za-z_][A-Za-z0-9_]*$/)
        // Not after a digit (1e5), and only once something is typed
        if (!match || (match.index > 0 && /[0-9.]/.test(before[match.index - 1])))
            return close()
        start = match.index
        typed = match[0]
        const lower = typed.toLowerCase()
        const known = PhysicsSetup.expressionWords()
        words = known.filter(function(word) {
            return word.toLowerCase().startsWith(lower) && word !== typed
        }).slice(0, 8)
        current = known.indexOf(typed) >= 0 ? -1 : 0
        if (words.length > 0)
            open()
        else
            close()
    }
    function accept(word) {
        const text = field.text
        const end = start + typed.length
        const isFunction = PhysicsSetup.expressionWords().indexOf(word) >= 0 && /^[a-z0-9]+$/.test(word)
                           && ["pi", "e"].indexOf(word) < 0 && !PhysicsSetup.parameterList.some(function(p) { return p.name === word })
        field.text = text.slice(0, start) + word + (isFunction ? "(" : "") + text.slice(end)
        field.cursorPosition = start + word.length + (isFunction ? 1 : 0)
        close()
    }
    // True when the key was for the list
    function handleKey(event) {
        if (!visible)
            return false
        if (event.key === Qt.Key_Down) { current = (current + 1) % words.length; return true }
        if (event.key === Qt.Key_Up) { current = current <= 0 ? words.length - 1 : current - 1; return true }
        if (current < 0 && event.key !== Qt.Key_Escape) { close(); return false }
        if (event.key === Qt.Key_Tab || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) { accept(words[current]); return true }
        if (event.key === Qt.Key_Escape) { close(); return true }
        return false
    }

    y: field.height + 2
    width: Math.max(field.width, 140)
    padding: 2
    focus: false
    closePolicy: Popup.CloseOnPressOutsideParent
    background: Rectangle { color: Style.panelColor; border.color: Style.handleColor; radius: 4 }

    contentItem: Column {
        Repeater {
            model: root.words
            Rectangle {
                required property string modelData
                required property int index
                width: root.width - 4
                height: 20
                radius: 3
                color: index === root.current ? Style.accentBackground : (pick.hovered ? Style.hoverColor : "transparent")
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 6
                    text: modelData
                    color: index === root.current ? Style.accentText : Style.white
                    font.pixelSize: 11
                    font.family: "monospace"
                }
                HoverHandler { id: pick }
                TapHandler { onTapped: root.accept(modelData) }
            }
        }
    }
}
