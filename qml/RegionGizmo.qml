import QtQuick
import PhysicsSetup
import "."

// The setFields regions of Initial Conditions in the 3D view, with the mesh faded so they
// show: each shape see-through, and the chosen one's arrows, which move and resize it
// (PhysicsSetup.selectorScene, dragSelector). A drag is saved as it goes, a few times a
// second, and when it ends.
Item {
    id: root

    property var viewport: null
    property bool active: false
    // The initialization items, from the region's view
    property var items: []
    // The item whose arrows show; the first when empty or gone
    property string chosen: ""
    // What a drag lands on: a round length about a hundredth of the mesh's diagonal
    property real step: 0

    // While an arrow is dragged: the item, its selector when pressed, and the newest one
    property string dragItem: ""
    property var dragBase: null
    property var dragSelector: null

    function chosenItem() {
        for (const item of items) {
            if (item.name === chosen && item.selector && item.selector.type)
                return item
        }
        for (const item of items) {
            if (item.selector && item.selector.type)
                return item
        }
        return null
    }
    function selectorOf(item) {
        return item.name === dragItem && dragSelector ? dragSelector : item.selector
    }
    function redraw() {
        if (!viewport)
            return
        if (!active) {
            viewport.setRegionMarkers([])
            viewport.setMeshFaded(false)
            return
        }
        const target = chosenItem()
        const scenes = []
        for (const item of items) {
            const selector = selectorOf(item)
            if (!selector || !selector.type)
                continue
            const scene = PhysicsSetup.selectorScene(JSON.stringify(selector))
            if (!scene.type)
                continue
            scene.active = target !== null && item.name === target.name
            if (item.colour)
                scene.colour = item.colour
            scenes.push(scene)
        }
        viewport.setRegionMarkers(scenes)
        viewport.setMeshFaded(scenes.length > 0)
    }
    function save() {
        if (dragItem === "" || !dragSelector)
            return
        const item = items.find(function(candidate) { return candidate.name === dragItem })
        if (item)
            PhysicsSetup.setValueJson(item.path + "/selector", JSON.stringify(dragSelector))
    }

    onActiveChanged: redraw()
    onItemsChanged: redraw()
    onChosenChanged: redraw()
    onViewportChanged: redraw()
    Component.onDestruction: if (viewport) { viewport.setRegionMarkers([]); viewport.setMeshFaded(false) }

    Timer {
        id: saving
        interval: 250
        onTriggered: root.save()
    }
    Connections {
        target: root.active ? root.viewport : null
        function onRegionHandleDragged(handle, distance) {
            const item = root.chosenItem()
            if (!item)
                return
            if (root.dragBase === null) {
                root.dragItem = item.name
                root.dragBase = item.selector
            }
            root.dragSelector = JSON.parse(PhysicsSetup.dragSelector(JSON.stringify(root.dragBase), handle, distance, root.step))
            root.redraw()
            if (!saving.running)
                saving.start()
        }
        function onRegionHandleReleased() {
            saving.stop()
            root.save()
            root.dragItem = ""
            root.dragBase = null
            root.dragSelector = null
            root.redraw()
        }
    }
}
