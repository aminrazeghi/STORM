import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A list of points, such as probe locations: one row of x, y, z each
ColumnLayout {
    id: root

    property string title: ""
    property var points: []
    // The setting's scope path and its value as JSON, for expressions (NumberField)
    property string path: ""
    property string currentJson: ""
    signal edited(var points)

    function replaced(index, axis, number) {
        const next = points.map(function(point) { return point.slice() })
        next[index][axis] = number
        return next
    }

    spacing: 3

    Label { text: root.title; font.pixelSize: 11; color: Style.textColor }
    // By count, not the list: an edit replaces the list, and rows made again would
    // lose the focus, so Tab could not go on to the next field
    Repeater {
        model: root.points.length
        RowLayout {
            id: pointRow
            required property int index
            readonly property var modelData: root.points[index]
            Layout.fillWidth: true
            spacing: 3
            PointFields {
                Layout.fillWidth: true
                point: pointRow.modelData
                path: root.path
                pointerPrefix: pointRow.index + "/"
                currentJson: root.currentJson
                onEdited: function(axis, number) { root.edited(root.replaced(pointRow.index, axis, number)) }
            }
            ToolButton {
                implicitWidth: 22
                implicitHeight: 22
                text: "×"
                enabled: root.points.length > 1
                onClicked: root.edited(root.points.filter(function(point, index) { return index !== pointRow.index }))
            }
        }
    }
    AppButton {
        text: qsTr("Add point")
        implicitHeight: 24
        onClicked: root.edited(root.points.concat([root.points.length > 0 ? root.points[root.points.length - 1].slice() : [0, 0, 0]]))
    }
}
