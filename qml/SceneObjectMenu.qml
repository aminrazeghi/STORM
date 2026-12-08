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

    function openFor(item, x, y, keys, label, shown, setShown) {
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
        text: root.shown ? qsTr("Hide") : qsTr("Show")
        iconSource: root.shown ? "../icons/view-eye-off.svg" : "../icons/view-eye.svg"
        onTriggered: if (root.setShown) root.setShown(!root.shown)
    }
}
