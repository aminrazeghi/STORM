import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The patch each side of the blockMesh domain belongs to, one row per side
ColumnLayout {
    id: root

    required property var domain

    readonly property var sides: ["xMin", "xMax", "yMin", "yMax", "zMin", "zMax"]

    spacing: 4

    Repeater {
        model: root.sides
        RowLayout {
            id: row
            required property int index
            required property string modelData
            readonly property string patch: root.domain.patches !== undefined ? root.domain.patches[index] : modelData
            Layout.fillWidth: true
            spacing: 4

            Label {
                text: row.modelData
                font.pixelSize: 11
                color: Style.textColor
                Layout.preferredWidth: 32
            }
            TextField {
                id: nameField
                Layout.fillWidth: true
                implicitHeight: 26
                text: row.patch
                color: acceptableInput ? Style.white : Style.errorColor
                font.pixelSize: 11
                leftPadding: 4
                rightPadding: 4
                topPadding: 2
                bottomPadding: 2
                selectByMouse: true
                validator: RegularExpressionValidator { regularExpression: /[A-Za-z_][A-Za-z0-9_.-]*/ }
                background: Rectangle { radius: 4; color: Style.fieldColor; border.color: nameField.activeFocus ? Style.highlightColor : Style.handleColor }
                ToolTip.text: qsTr("Sides with the same name form one patch")
                ToolTip.visible: hovered
                ToolTip.delay: 500

                onEditingFinished: {
                    if (text !== row.patch)
                        MeshWorkflow.setPatchName(row.index, text)
                }
                // Something unusable, like an empty field, goes back to the current name
                onActiveFocusChanged: {
                    if (!activeFocus && !acceptableInput)
                        text = Qt.binding(function() { return row.patch })
                }
            }
        }
    }
}
