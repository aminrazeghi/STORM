import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// One opening of a fluid domain: the name of the part its cap becomes, and a point on
// its rim
ColumnLayout {
    id: root

    required property int index
    required property var opening
    signal renamed(string name)
    signal moved(int axis, double value)
    signal removed()

    spacing: 3

    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        TextField {
            Layout.fillWidth: true
            implicitHeight: 26
            font.pixelSize: 11
            text: root.opening.name
            selectByMouse: true
            color: Style.white
            ToolTip.text: qsTr("The name of the part this opening's cap becomes")
            ToolTip.visible: hovered
            ToolTip.delay: 500
            background: Rectangle { radius: 4; color: Style.fieldColor; border.color: parent.activeFocus ? Style.highlightColor : Style.handleColor }
            onEditingFinished: if (text.trim() !== root.opening.name) root.renamed(text.trim())
        }
        ToolButton {
            implicitWidth: 22
            implicitHeight: 22
            ToolTip.text: qsTr("Remove this opening")
            ToolTip.visible: hovered
            ToolTip.delay: 400
            onClicked: root.removed()
            contentItem: Text { text: "✕"; font.pixelSize: 11; color: Style.errorColor; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
            background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
        }
    }
    PointFields {
        Layout.fillWidth: true
        Layout.leftMargin: 12
        point: root.opening.point
        onEdited: function(axis, value) { root.moved(axis, value) }
    }
}
