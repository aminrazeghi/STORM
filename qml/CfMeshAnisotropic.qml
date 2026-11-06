import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// cfMesh's anisotropic sources: boxes and planes where the cells are stretched or
// squeezed
ColumnLayout {
    id: root

    readonly property var settings: MeshWorkflow.cfMesh

    spacing: 6

    SectionTitle { title: qsTr("Anisotropic sources") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Regions where the cells are stretched or squeezed, for physics that needs them. Two sources must not overlap.")
    }
    CfMeshEntryList {
        Layout.fillWidth: true
        path: "anisotropicSources"
        items: root.settings.anisotropicSources
        typeKey: "type"
        nameLabel: qsTr("Source")
        addLabel: qsTr("Add anisotropic source")
        defaults: ({ type: "box", centre: [0, 0, 0], lengths: [1, 1, 1], scales: [1, 1, 1],
                     origin: [0, 0, 0], normal: [0, 0, 1], scalingDistance: 1, scalingFactor: 1 })
        fields: [
            { key: "type", label: qsTr("Shape"), kind: "choice", choices: root.settings.options.anisotropicTypes },
            { key: "centre", label: qsTr("Centre"), kind: "vector", types: ["box"] },
            { key: "lengths", label: qsTr("Lengths"), kind: "vector", types: ["box"], hint: qsTr("Along x, y and z") },
            { key: "scales", label: qsTr("Scales"), kind: "vector", types: ["box"], hint: qsTr("Below 1 makes the cells smaller along that axis, above 1 larger") },
            { key: "origin", label: qsTr("Origin"), kind: "vector", types: ["plane"] },
            { key: "normal", label: qsTr("Normal"), kind: "vector", types: ["plane"], hint: qsTr("Pointing to the side that is refined") },
            { key: "scalingDistance", label: qsTr("Scaling distance"), kind: "number", types: ["plane"], hint: qsTr("Distance from the plane over which the cells are scaled") },
            { key: "scalingFactor", label: qsTr("Scaling factor"), kind: "number", types: ["plane"], hint: qsTr("Along the normal: below 1 makes the cells smaller, above 1 larger") }
        ]
    }
}
