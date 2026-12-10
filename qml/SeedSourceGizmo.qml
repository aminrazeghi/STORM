import QtQuick
import Results
import "."

// The streamlines' seed source in the 3D view (VtkViewport.setSeedSourceMarker), with its
// arrows while they are shown: coloured ones move it along x, y, or z, and the others move
// a line's end or resize a sphere, cylinder, or rectangle (SeedSource::handles). The shape
// follows a drag as it goes; the source is saved, and the streamlines traced again, when
// the arrow is let go.
Item {
    id: root

    property var viewport: null
    // Whether the source is drawn at all, and whether with its arrows
    property bool shown: false
    property bool handles: true
    property var source: ({})
    // What a drag lands on: a round length about a hundredth of the mesh's diagonal
    property real step: 0
    signal edited(var source)

    // While an arrow is dragged: the source when pressed, and the newest one
    property var dragBase: null
    property var dragSource: null

    function redraw() {
        if (!viewport)
            return
        const drawn = dragSource || source
        viewport.setSeedSourceMarker(shown && drawn && drawn.type
                                     ? Results.seedSourceScene(JSON.stringify(drawn), handles) : ({}))
    }

    onShownChanged: redraw()
    onHandlesChanged: redraw()
    onSourceChanged: redraw()
    onViewportChanged: redraw()
    Component.onDestruction: if (viewport) viewport.setSeedSourceMarker({})

    Connections {
        target: root.shown && root.handles ? root.viewport : null
        function onSeedHandleDragged(handle, distance) {
            if (root.dragBase === null)
                root.dragBase = root.source
            root.dragSource = JSON.parse(Results.dragSeedSource(JSON.stringify(root.dragBase), handle, distance, root.step))
            root.redraw()
        }
        function onSeedHandleReleased() {
            const dragged = root.dragSource
            root.dragBase = null
            root.dragSource = null
            if (dragged)
                root.edited(dragged)
            else
                root.redraw()
        }
    }
}
