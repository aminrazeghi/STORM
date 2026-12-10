import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Results
import "."

// The streamlines' seed source: a line, sphere, cylinder, or rectangle (SeedSource), its
// numbers in metres. Choosing another type starts it where it fits the mesh.
ColumnLayout {
    id: root

    // The source, an object as SeedSource's JSON
    property var source: ({})
    // The mesh's [xMin, xMax, yMin, yMax, zMin, zMax], for a new type's place
    property var bounds: [0, 1, 0, 1, 0, 1]
    signal edited(var source)

    readonly property string type: source.type || "line"

    function changed(key, value) {
        const next = JSON.parse(JSON.stringify(root.source))
        next[key] = value
        root.edited(next)
    }

    spacing: 4

    ChoiceSettingRow {
        Layout.fillWidth: true
        label: qsTr("Seed source")
        hint: qsTr("Where the streamlines start: seeds along a line, through a sphere or a cylinder, or on a rectangle")
        value: root.type
        choices: ["line", "sphere", "cylinder", "rectangle"]
        labels: [qsTr("Line"), qsTr("Sphere"), qsTr("Cylinder"), qsTr("Rectangle")]
        onEdited: function(text) {
            if (text !== root.type)
                root.edited(JSON.parse(Results.defaultSeedSource(text, root.bounds)))
        }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        visible: root.type === "line" || root.type === "cylinder"
        label: root.type === "line" ? qsTr("From (m)") : qsTr("Axis start (m)")
        value: root.source.p1 || [0, 0, 0]
        onEdited: function(v) { root.changed("p1", v) }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        visible: root.type === "line" || root.type === "cylinder"
        label: root.type === "line" ? qsTr("To (m)") : qsTr("Axis end (m)")
        value: root.source.p2 || [0, 0, 0]
        onEdited: function(v) { root.changed("p2", v) }
    }
    VectorSettingRow {
        Layout.fillWidth: true
        visible: root.type === "sphere" || root.type === "rectangle"
        label: qsTr("Centre (m)")
        value: root.source.centre || [0, 0, 0]
        onEdited: function(v) { root.changed("centre", v) }
    }
    SettingRow {
        Layout.fillWidth: true
        visible: root.type === "sphere" || root.type === "cylinder"
        label: qsTr("Radius (m)")
        minimum: 0
        value: root.source.radius || 0
        onEdited: function(n) { root.changed("radius", n) }
    }
    ChoiceSettingRow {
        Layout.fillWidth: true
        visible: root.type === "rectangle"
        label: qsTr("Facing")
        hint: qsTr("The axis the rectangle is across")
        value: root.source.normal || "x"
        choices: ["x", "y", "z"]
        labels: [qsTr("Across x"), qsTr("Across y"), qsTr("Across z")]
        onEdited: function(text) { root.changed("normal", text) }
    }
    SettingRow {
        Layout.fillWidth: true
        visible: root.type === "rectangle"
        label: (root.source.normal || "x") === "x" ? qsTr("Width along y (m)") : qsTr("Width along x (m)")
        minimum: 0
        value: root.source.width || 0
        onEdited: function(n) { root.changed("width", n) }
    }
    SettingRow {
        Layout.fillWidth: true
        visible: root.type === "rectangle"
        label: (root.source.normal || "x") === "z" ? qsTr("Height along y (m)") : qsTr("Height along z (m)")
        minimum: 0
        value: root.source.height || 0
        onEdited: function(n) { root.changed("height", n) }
    }
}
