import QtQuick
import QtQuick.Controls
import "."

// Right-click on a row of the project tree: what the view can do with that object (a CAD
// item or body, an STL or part, a mesh region or patch). Acts on the view's selection,
// isolation, and X-ray; Hide and Show do what the row's own eye does.
ViewMenu {
    id: root

    property var viewport: null
    // SceneObjects keys of the row: ["body:<id>/<index>"], ["patch:<name>"], or an STL
    // patch's parts
    property var keys: []
    property string label: ""
    // Whether it has an eye, and what it says
    property bool hasEye: true
    property bool shown: true
    // The row's eye: called with whether to show it
    property var setShown: null

    readonly property bool selected: root.viewport !== null && root.keys.length > 0
                                     && root.keys.every(function(key) { return root.viewport.selectedObjects.indexOf(key) >= 0 })

    // A STEP file's bodies the row stands for, {id, indices, editable}: Delete and Combine
    // edit that file; null for other rows
    property var bodies: null
    readonly property int bodyCount: root.bodies ? root.bodies.indices.length : 0
    signal deleteBodiesRequested(string id, var indices)
    signal combineBodiesRequested(string id, var indices)

    function openFor(item, x, y, keys, label, shown, setShown, bodies) {
        root.bodies = bodies || null
        root.keys = keys
        root.label = label
        root.hasEye = setShown !== undefined && setShown !== null
        root.shown = shown
        root.setShown = setShown || null
        popup(item, x, y)
    }

    ViewMenuItem {
        text: qsTr("Select %1").arg(root.label)
        iconSource: "../icons/view-focus.svg"
        onTriggered: root.viewport.selectObjects(root.keys)
    }
    ViewMenuItem {
        text: root.selected ? qsTr("Remove from Selection") : qsTr("Add to Selection")
        hint: qsTr("Ctrl+Click")
        onTriggered: {
            const selected = root.viewport.selectedObjects.slice()
            root.viewport.selectObjects(root.selected ? selected.filter(function(key) { return root.keys.indexOf(key) < 0 })
                                                      : selected.concat(root.keys.filter(function(key) { return selected.indexOf(key) < 0 })))
        }
    }
    ViewMenuSeparator {}
    ViewMenuItem {
        text: qsTr("Focus")
        iconSource: "../icons/view-fit.svg"
        hint: "F"
        onTriggered: root.viewport.focusObjects(root.keys)
    }
    ViewMenuItem {
        text: qsTr("Isolate")
        iconSource: "../icons/view-isolate.svg"
        onTriggered: root.viewport.isolateObjects(root.keys)
    }
    ViewMenuItem {
        text: qsTr("End Isolation")
        visible: root.viewport !== null && root.viewport.isolatedObjects.length > 0
        height: visible ? implicitHeight : 0
        onTriggered: root.viewport.endIsolation()
    }
    ViewMenuItem {
        text: qsTr("X-ray Around It")
        iconSource: "../icons/view-xray.svg"
        // Selects it and ghosts the rest, so what hides it shows through
        onTriggered: {
            root.viewport.selectObjects(root.keys)
            root.viewport.setXray(true)
        }
    }
    ViewMenuSeparator {}
    ViewMenuItem {
        visible: root.hasEye
        height: visible ? implicitHeight : 0
        text: root.keys.length > 1 ? (root.shown ? qsTr("Hide Selection") : qsTr("Show Selection"))
                                   : root.shown ? qsTr("Hide") : qsTr("Show")
        iconSource: root.shown ? "../icons/view-eye-off.svg" : "../icons/view-eye.svg"
        onTriggered: if (root.setShown) root.setShown(!root.shown)
    }
    ViewMenuSeparator {
        visible: root.bodies !== null && root.bodies.editable
        height: visible ? implicitHeight : 0
    }
    ViewMenuItem {
        visible: root.bodies !== null && root.bodies.editable && root.bodyCount >= 2
        height: visible ? implicitHeight : 0
        text: qsTr("Combine %1 Bodies into One").arg(root.bodyCount)
        // Their union, in the STEP file: one solid without the faces between them
        onTriggered: root.combineBodiesRequested(root.bodies.id, root.bodies.indices)
    }
    ViewMenuItem {
        visible: root.bodies !== null && root.bodies.editable
        height: visible ? implicitHeight : 0
        text: root.bodyCount === 1 ? qsTr("Delete Body") : qsTr("Delete %1 Bodies").arg(root.bodyCount)
        onTriggered: root.deleteBodiesRequested(root.bodies.id, root.bodies.indices)
    }
}
