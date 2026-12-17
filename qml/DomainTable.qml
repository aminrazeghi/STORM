import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// Two values per axis of the blockMesh domain, one row per axis
GridLayout {
    id: root

    required property var domain
    // Two columns: [{ title, kind, integer }]
    required property var fields

    readonly property bool hasDomain: domain.min !== undefined
    readonly property var axisNames: ["x", "y", "z"]

    columns: fields.length + 1
    rowSpacing: 4
    columnSpacing: 4

    Item { implicitWidth: 12 }
    Repeater {
        model: root.fields
        Label {
            required property var modelData
            text: modelData.title
            font.pixelSize: 11
            color: Style.textColor
            Layout.fillWidth: true
            Layout.preferredWidth: 10
            horizontalAlignment: Text.AlignHCenter
        }
    }

    Repeater {
        model: 3
        delegate: RowLayout {
            required property int index
            readonly property int axis: index
            Layout.columnSpan: root.fields.length + 1
            Layout.fillWidth: true
            spacing: 4

            Label {
                text: root.axisNames[axis]
                font.pixelSize: 11
                color: Style.textColor
                Layout.preferredWidth: 12
            }
            Repeater {
                model: root.fields
                NumberField {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 10
                    integer: modelData.integer
                    path: root.hasDomain ? "mesh/blockMesh" : ""
                    pointer: modelData.kind + "/" + axis
                    value: root.hasDomain ? root.domain[modelData.kind][axis] : 0
                    onEdited: function(number) { MeshWorkflow.setDomainValue(modelData.kind, axis, number) }
                }
            }
        }
    }
}
