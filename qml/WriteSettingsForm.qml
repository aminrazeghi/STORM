import QtQuick
import QtQuick.Layouts
import PhysicsSetup
import "."

// How the project's files are written (PhysicsSetup.writeSettings), each with what it
// does as its tooltip. Written to the project as they are edited, or, for a project not
// created yet, kept in chosen
ColumnLayout {
    id: root

    // false: only collected in chosen, {key: value}
    property bool writes: true
    property var chosen: ({})
    property var specs: []

    function refresh() {
        const base = PhysicsSetup.writeSettings(!root.writes)
        specs = base.map(function(spec) {
            const copy = Object.assign({}, spec)
            if (!root.writes && root.chosen[spec.key] !== undefined)
                copy.value = root.chosen[spec.key]
            return copy
        })
    }
    function reset() {
        chosen = ({})
        refresh()
    }

    Component.onCompleted: refresh()
    Connections {
        target: PhysicsSetup
        enabled: root.writes
        function onRegionChanged() { root.refresh() }
    }

    spacing: 4

    Repeater {
        model: root.specs
        ParameterField {
            required property var modelData
            Layout.fillWidth: true
            spec: modelData
            writes: root.writes
            evaluates: root.writes
            onEdited: function(value) {
                if (root.writes)
                    return
                const next = Object.assign({}, root.chosen)
                next[modelData.key] = value
                root.chosen = next
                root.refresh()
            }
        }
    }
}
