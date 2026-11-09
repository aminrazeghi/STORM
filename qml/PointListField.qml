import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A list of points, such as probe locations: one row of x, y, z each
ColumnLayout {
    id: root

    property string title: ""
    property var points: []
    signal edited(var points)

    function replaced(index, axis, number) {
        const next = points.map(function(point) { return point.slice() })
        next[index][axis] = number
        return next
    }

    spacing: 3

    Label { text: root.title; font.pixelSize: 11; color: Style.textColor }
    Repeater {
        model: root.points
        RowLayout {
            id: pointRow
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: 3
            PointFields {
                Layout.fillWidth: true
                point: pointRow.modelData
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
