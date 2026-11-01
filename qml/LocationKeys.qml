import QtQuick
import QtQml
import QtQuick.Window
import MeshWorkflow

// Moves the location in mesh with the keyboard, as the view shows the scene: each
// key goes along the world axis closest to that direction on screen
Item {
    id: root

    required property var viewport
    // A number field keeps its arrow keys, for moving its cursor
    readonly property bool keysActive: enabled && !(Window.activeFocusItem instanceof TextInput)

    readonly property var keys: [
        { name: "Left", right: -1, up: 0, away: 0 },
        { name: "Right", right: 1, up: 0, away: 0 },
        { name: "Up", right: 0, up: 1, away: 0 },
        { name: "Down", right: 0, up: -1, away: 0 },
        { name: "PgUp", right: 0, up: 0, away: 1 },
        { name: "PgDown", right: 0, up: 0, away: -1 }
    ]

    function move(key, fine) {
        const away = viewport.viewDirection
        const up = viewport.viewUp
        const right = away.crossProduct(up)
        const direction = right.times(key.right).plus(up.times(key.up)).plus(away.times(key.away))
        const sizes = [direction.x, direction.y, direction.z]
        var axis = 0
        for (var i = 1; i < 3; ++i) {
            if (Math.abs(sizes[i]) > Math.abs(sizes[axis]))
                axis = i
        }
        MeshWorkflow.nudgeLocation(axis, sizes[axis] > 0 ? 1 : -1, fine)
    }

    Instantiator {
        model: root.keys
        delegate: QtObject {
            required property var modelData
            readonly property Shortcut plain: Shortcut {
                sequence: modelData.name
                enabled: root.keysActive
                onActivated: root.move(modelData, false)
            }
            readonly property Shortcut fine: Shortcut {
                sequence: "Shift+" + modelData.name
                enabled: root.keysActive
                onActivated: root.move(modelData, true)
            }
        }
    }
}
