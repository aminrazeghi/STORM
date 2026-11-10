import QtQuick
import QtQuick.Layouts
import "."

// A read-only length along one axis: the axis, then the value in metres
Rectangle {
    id: root

    property string axis: ""
    property string value: ""

    implicitHeight: 30
    implicitWidth: 120
    radius: 4
    color: Style.fieldColor
    border.color: Style.handleColor

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Text {
            Layout.preferredWidth: 24
            horizontalAlignment: Text.AlignHCenter
            text: root.axis
            color: Style.mutedText
            font.pixelSize: 11
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Style.handleColor }
        Text {
            Layout.fillWidth: true
            Layout.rightMargin: 8
            horizontalAlignment: Text.AlignRight
            text: root.value + "  [m]"
            color: Style.white
            font.pixelSize: 12
            elide: Text.ElideLeft
        }
    }
}
