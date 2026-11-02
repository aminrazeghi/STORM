import QtQuick

// Drags the edge of a panel. A positive delta is right or down.
MouseArea {
    id: root

    property bool vertical: false
    signal dragged(real delta)

    property real startPosition: 0
    readonly property real position: vertical ? mapToItem(null, mouseX, mouseY).y : mapToItem(null, mouseX, mouseY).x

    cursorShape: vertical ? Qt.SizeVerCursor : Qt.SizeHorCursor
    preventStealing: true
    onPressed: startPosition = position
    onPositionChanged: {
        if (pressed) {
            const now = position
            dragged(now - startPosition)
            startPosition = now
        }
    }
}
