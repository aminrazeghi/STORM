import QtQuick
import QtQuick.Controls
import PhysicsSetup
import "."

// What a boundary's letter in the Boundaries list offers: each preset of bcPresets.json
// (Velocity Inlet, Mass Flow Inlet, Pressure Outlet, Wall, ...), which sets the role and
// every field's condition at once with its usual inputs, and the constraint roles
Menu {
    id: root

    property var patch: ({})
    property var presets: []
    property var roles: []

    // Inlets first, then outlets, openings, and walls, as a boundary is usually thought of
    readonly property var ordered: {
        const order = ["velocityInlet", "massFlowInlet", "pressureInlet", "pressureOutlet", "opening", "wall"]
        const rank = function(preset) { const at = order.indexOf(preset.id); return at < 0 ? order.length : at }
        return Array.from(presets).sort(function(a, b) { return rank(a) - rank(b) })
    }
    readonly property var constraints: roles.filter(function(role) {
        return ["empty", "symmetry", "symmetryPlane", "wedge", "cyclic"].indexOf(role) >= 0
    })
    function roleLabel(role) {
        return ({ empty: qsTr("Empty"), symmetry: qsTr("Symmetry"), symmetryPlane: qsTr("Symmetry Plane"),
                  wedge: qsTr("Wedge"), cyclic: qsTr("Cyclic") })[role] || role
    }

    Repeater {
        model: root.ordered
        MenuItem {
            required property var modelData
            text: modelData.label
            checkable: true
            checked: (root.patch.preset || "") === modelData.id
            onTriggered: PhysicsSetup.applyPresetJson(root.patch.path, modelData.id, "{}")
        }
    }
    MenuSeparator { visible: root.constraints.length > 0 }
    Repeater {
        model: root.constraints
        MenuItem {
            required property string modelData
            text: root.roleLabel(modelData)
            checkable: true
            checked: root.patch.role === modelData
            onTriggered: PhysicsSetup.setValueJson(root.patch.path + "/role", JSON.stringify(modelData))
        }
    }
}
