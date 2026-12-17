import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import AppConfig
import PhysicsSetup
import "."

// Where something applies (selectors.schema.json): a box, a sphere, a cylinder, the
// inside or outside of a closed STL of the project, or everything below a level (a liquid
// filled to a height, its surface tilted for sloshing)
ColumnLayout {
    id: root

    property string title: ""
    property var selector: null
    // The mesh's [xMin, xMax, yMin, yMax, zMin, zMax], where a new shape starts
    property var bounds: [0, 1, 0, 1, 0, 1]
    // What a new shape's numbers land on, so they read as round numbers
    property real step: 0
    // Which way is up, against gravity: a new level's normal
    property var up: [0, 0, 1]
    // The setting's scope path, for expressions of its numbers (NumberField)
    property string path: ""
    readonly property string json: selector ? JSON.stringify(selector) : ""
    signal edited(var selector)

    // Within the mesh: a box over its middle half, a sphere at its middle, a cylinder along
    // its longest side, and an STL's outside point just inside a corner
    function round(value) {
        if (!(step > 0))
            return value
        // Divided rather than multiplied by a fine step, so 0.15 is 0.15
        return step < 1 ? Math.round(value / step) / Math.round(1 / step) : Math.round(value / step) * step
    }
    function at(axis, fraction) { return round(bounds[2 * axis] + fraction * (bounds[2 * axis + 1] - bounds[2 * axis])) }
    function point(fraction) { return [at(0, fraction), at(1, fraction), at(2, fraction)] }
    function size(axis) { return bounds[2 * axis + 1] - bounds[2 * axis] }
    function startingShape(type) {
        if (type === "box")
            return { type: "box", min: point(0.25), max: point(0.75) }
        if (type === "sphere")
            return { type: "sphere", centre: point(0.5), radius: round(0.25 * Math.min(size(0), size(1), size(2))) || 0.1 }
        if (type === "cylinder") {
            let longest = 0
            for (let axis = 1; axis < 3; ++axis)
                if (size(axis) > size(longest))
                    longest = axis
            const p1 = point(0.5)
            const p2 = point(0.5)
            p1[longest] = at(longest, 0.25)
            p2[longest] = at(longest, 0.75)
            const across = [0, 1, 2].filter(function(axis) { return axis !== longest }).map(size)
            return { type: "cylinder", p1: p1, p2: p2, radius: round(0.25 * Math.min(across[0], across[1])) || 0.1 }
        }
        if (type === "level") {
            // Half full, its surface across the mesh's middle
            return { type: "level", point: point(0.5), normal: root.up }
        }
        return { type: "surface", geometry: root.surfaces.length > 0 ? root.surfaces[0] : "", side: "inside", outsidePoint: point(0.01) }
    }

    readonly property string kind: selector && selector.type ? selector.type : ""
    // The project's STLs in geometry/, refreshed when one is imported
    property var surfaces: PhysicsSetup.selectorSurfaces()
    function changed(key, value) {
        const next = Object.assign({}, selector)
        next[key] = value
        edited(next)
    }

    spacing: 3

    ChoiceSettingRow {
        Layout.fillWidth: true
        label: root.title
        value: root.kind
        choices: ["level", "box", "sphere", "cylinder", "surface"]
        labels: [qsTr("Below a level (fill height)"), qsTr("Box"), qsTr("Sphere"), qsTr("Cylinder"), qsTr("Inside or outside an STL")]
        emptyLabel: qsTr("Choose…")
        onEdited: function(type) { root.edited(root.startingShape(type)) }
    }
    VectorSettingRow { Layout.fillWidth: true; visible: root.kind === "box"; label: qsTr("Min (m)"); value: root.selector && root.selector.min ? root.selector.min : [0, 0, 0]; path: root.path !== "" && root.selector && root.selector.min ? root.path : ""; pointerPrefix: "min/"; currentJson: root.json; unit: "m"; onEdited: function(v) { root.changed("min", v) } }
    VectorSettingRow { Layout.fillWidth: true; visible: root.kind === "box"; label: qsTr("Max (m)"); value: root.selector && root.selector.max ? root.selector.max : [1, 1, 1]; path: root.path !== "" && root.selector && root.selector.max ? root.path : ""; pointerPrefix: "max/"; currentJson: root.json; unit: "m"; onEdited: function(v) { root.changed("max", v) } }
    VectorSettingRow { Layout.fillWidth: true; visible: root.kind === "sphere"; label: qsTr("Centre (m)"); value: root.selector && root.selector.centre ? root.selector.centre : [0, 0, 0]; path: root.path !== "" && root.selector && root.selector.centre ? root.path : ""; pointerPrefix: "centre/"; currentJson: root.json; unit: "m"; onEdited: function(v) { root.changed("centre", v) } }
    VectorSettingRow { Layout.fillWidth: true; visible: root.kind === "cylinder"; label: qsTr("Axis start (m)"); value: root.selector && root.selector.p1 ? root.selector.p1 : [0, 0, 0]; path: root.path !== "" && root.selector && root.selector.p1 ? root.path : ""; pointerPrefix: "p1/"; currentJson: root.json; unit: "m"; onEdited: function(v) { root.changed("p1", v) } }
    VectorSettingRow { Layout.fillWidth: true; visible: root.kind === "cylinder"; label: qsTr("Axis end (m)"); value: root.selector && root.selector.p2 ? root.selector.p2 : [0, 0, 1]; path: root.path !== "" && root.selector && root.selector.p2 ? root.path : ""; pointerPrefix: "p2/"; currentJson: root.json; unit: "m"; onEdited: function(v) { root.changed("p2", v) } }
    SettingRow { Layout.fillWidth: true; visible: root.kind === "sphere" || root.kind === "cylinder"; label: qsTr("Radius (m)"); minimum: 0; value: root.selector && root.selector.radius ? root.selector.radius : 0.1; path: root.path; pointer: "radius"; currentJson: root.json; unit: "m"; onEdited: function(n) { root.changed("radius", n) } }

    // ── Level: everything below a plane ──
    function dotted(a, b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] }
    function unit(v) {
        const length = Math.sqrt(dotted(v, v))
        return length > 0 ? [v[0] / length, v[1] / length, v[2] / length] : [0, 0, 1]
    }
    readonly property var levelNormal: unit(selector && selector.normal ? selector.normal : up)
    readonly property var levelPoint: selector && selector.point ? selector.point : [0, 0, 0]
    SettingRow {
        Layout.fillWidth: true
        visible: root.kind === "level"
        label: qsTr("Height (m)")
        hint: qsTr("Of the surface's point, against gravity: everything below the surface is set")
        readonly property var upward: root.unit(root.up)
        // Up along an axis, the height is one coordinate of the point, which an expression gives
        readonly property int axis: upward.findIndex(function(component) { return component === 1 })
        path: axis >= 0 && root.selector && root.selector.point ? root.path : ""
        pointer: axis >= 0 ? "point/" + axis : ""
        currentJson: root.json
        unit: "m"
        value: root.round(root.dotted(root.levelPoint, upward))
        onEdited: function(height) {
            const n = upward
            const p = root.levelPoint
            const rise = height - root.dotted(p, n)
            root.changed("point", [p[0] + rise * n[0], p[1] + rise * n[1], p[2] + rise * n[2]])
        }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        visible: root.kind === "level"
        label: qsTr("Point on the surface (m)")
        hint: qsTr("Where a tilted surface passes; for a level one, only its height matters")
        value: root.levelPoint
        path: root.path !== "" && root.selector && root.selector.point ? root.path : ""
        pointerPrefix: "point/"
        currentJson: root.json
        unit: "m"
        onEdited: function(v) { root.changed("point", v) }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        visible: root.kind === "level"
        label: qsTr("Up")
        hint: qsTr("The surface's normal, out of what is set: against gravity for a level surface, tilted for a sloshing start, such as (0.17 0 0.98) for 10° about y")
        value: root.selector && root.selector.normal ? root.selector.normal : root.up
        path: root.path !== "" && root.selector && root.selector.normal ? root.path : ""
        pointerPrefix: "normal/"
        currentJson: root.json
        onEdited: function(v) { if (root.dotted(v, v) > 0) root.changed("normal", v) }
    }

    // ── Surface: an STL of the project, which the case reads a copy of ──
    ChoiceSettingRow {
        Layout.fillWidth: true
        visible: root.kind === "surface"
        label: qsTr("STL")
        value: root.selector && root.selector.geometry ? root.selector.geometry : ""
        choices: root.surfaces
        emptyLabel: qsTr("Choose…")
        onEdited: function(name) { root.changed("geometry", name) }
    }
    AppButton {
        visible: root.kind === "surface"
        text: qsTr("Import STL…")
        onClicked: stlDialog.open()
    }
    ChoiceSettingRow {
        Layout.fillWidth: true
        visible: root.kind === "surface"
        label: qsTr("Cells")
        value: root.selector && root.selector.side ? root.selector.side : "inside"
        choices: ["inside", "outside"]
        labels: [qsTr("Inside the surface"), qsTr("Outside the surface")]
        onEdited: function(side) { root.changed("side", side) }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        visible: root.kind === "surface"
        label: qsTr("Move by (m)")
        hint: qsTr("Where the STL is moved to, from where its file has it; the case reads a moved copy")
        value: root.selector && root.selector.translate ? root.selector.translate : [0, 0, 0]
        path: root.path !== "" && root.selector && root.selector.translate ? root.path : ""
        pointerPrefix: "translate/"
        currentJson: root.json
        unit: "m"
        onEdited: function(v) { root.changed("translate", v) }
    }
    SettingRow {
        Layout.fillWidth: true
        visible: root.kind === "surface"
        label: qsTr("Scale")
        hint: qsTr("About the middle of the STL's bounding box; 1 keeps its size")
        value: root.selector && root.selector.scale ? root.selector.scale : 1
        path: root.path
        pointer: "scale"
        currentJson: root.json
        onEdited: function(n) { if (n > 0) root.changed("scale", n) }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        visible: root.kind === "surface"
        label: qsTr("Outside point (m)")
        hint: qsTr("A point of the mesh outside the STL: the cells reached from it without crossing the surface are its outside")
        value: root.selector && root.selector.outsidePoint ? root.selector.outsidePoint : [0, 0, 0]
        path: root.path !== "" && root.selector && root.selector.outsidePoint ? root.path : ""
        pointerPrefix: "outsidePoint/"
        currentJson: root.json
        unit: "m"
        onEdited: function(v) { root.changed("outsidePoint", v) }
    }
    Label {
        Layout.fillWidth: true
        visible: root.kind === "surface"
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("The STL must be closed. It is kept in the project's geometry folder, which Export for HPC includes, and copied into the case; it is not meshed. Cells the surface cuts keep their starting value.")
    }
    FileDialog {
        id: stlDialog
        title: qsTr("Choose a closed STL")
        nameFilters: [qsTr("STL files (*.stl *.STL)"), qsTr("All files (*)")]
        onAccepted: {
            const name = PhysicsSetup.importSelectorSurface(ConfigManager.localPath(selectedFile))
            root.surfaces = PhysicsSetup.selectorSurfaces()
            if (name !== "")
                root.changed("geometry", name)
        }
    }
}
