import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Where something applies (selectors.schema.json): a box, a sphere, or a cylinder
ColumnLayout {
    id: root

    property string title: ""
    property var selector: null
    signal edited(var selector)

    readonly property string kind: selector && selector.type ? selector.type : ""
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
        choices: ["box", "sphere", "cylinder"]
        emptyLabel: qsTr("Choose…")
        onEdited: function(type) {
            if (type === "box")
                root.edited({ type: "box", min: [0, 0, 0], max: [1, 1, 1] })
            else if (type === "sphere")
                root.edited({ type: "sphere", centre: [0, 0, 0], radius: 0.1 })
            else if (type === "cylinder")
                root.edited({ type: "cylinder", p1: [0, 0, 0], p2: [0, 0, 1], radius: 0.1 })
        }
    }
    VectorSettingRow { Layout.fillWidth: true; visible: root.kind === "box"; label: qsTr("Min (m)"); value: root.selector && root.selector.min ? root.selector.min : [0, 0, 0]; onEdited: function(v) { root.changed("min", v) } }
    VectorSettingRow { Layout.fillWidth: true; visible: root.kind === "box"; label: qsTr("Max (m)"); value: root.selector && root.selector.max ? root.selector.max : [1, 1, 1]; onEdited: function(v) { root.changed("max", v) } }
    VectorSettingRow { Layout.fillWidth: true; visible: root.kind === "sphere"; label: qsTr("Centre (m)"); value: root.selector && root.selector.centre ? root.selector.centre : [0, 0, 0]; onEdited: function(v) { root.changed("centre", v) } }
    VectorSettingRow { Layout.fillWidth: true; visible: root.kind === "cylinder"; label: qsTr("Axis start (m)"); value: root.selector && root.selector.p1 ? root.selector.p1 : [0, 0, 0]; onEdited: function(v) { root.changed("p1", v) } }
    VectorSettingRow { Layout.fillWidth: true; visible: root.kind === "cylinder"; label: qsTr("Axis end (m)"); value: root.selector && root.selector.p2 ? root.selector.p2 : [0, 0, 1]; onEdited: function(v) { root.changed("p2", v) } }
    SettingRow { Layout.fillWidth: true; visible: root.kind === "sphere" || root.kind === "cylinder"; label: qsTr("Radius (m)"); minimum: 0; value: root.selector && root.selector.radius ? root.selector.radius : 0.1; onEdited: function(n) { root.changed("radius", n) } }
}
