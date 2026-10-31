import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Asks before replacing a generated file that was changed outside Ryujin
Dialog {
    id: root
    title: qsTr("Overwrite edited file?")
    modal: true
    anchors.centerIn: parent
    width: Math.min(600, parent.width - 40)
    height: Math.min(440, parent.height - 40)

    property string file: ""
    property string change: ""

    contentItem: ColumnLayout {
        spacing: 8
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Style.textColor
            text: qsTr("%1 was changed outside Ryujin. Generating will replace those changes:").arg(root.file)
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            TextArea {
                readOnly: true
                text: root.change
                font.family: "monospace"
                font.pixelSize: 11
                color: Style.textColor
                background: Rectangle { color: Style.consoleBackground }
            }
        }
    }

    footer: DialogButtonBox {
        Button { text: qsTr("Overwrite"); DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        Button { text: qsTr("Cancel"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
    }

    background: Rectangle {
        color: Style.backgroundColor
        border.color: Style.headerColor
        radius: 8
    }
}
