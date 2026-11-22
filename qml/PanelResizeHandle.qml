import QtQuick

// Drags the edge of a panel. A positive delta is right or down.
MouseArea {
    id: root

    property bool vertical: false
    signal dragged(real delta)

    property real startPosition: 0
    // In the window, read at each event: the handle may move with the edge it drags
    function windowPosition(mouse) {
        const point = mapToItem(null, mouse.x, mouse.y)
        return vertical ? point.y : point.x
    }

    cursorShape: vertical ? Qt.SizeVerCursor : Qt.SizeHorCursor
    preventStealing: true
    onPressed: function(mouse) { startPosition = windowPosition(mouse) }
    onPositionChanged: function(mouse) {
        if (pressed) {
            const now = windowPosition(mouse)
            dragged(now - startPosition)
            startPosition = now
        }
    }
}
