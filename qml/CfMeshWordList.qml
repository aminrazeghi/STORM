import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// A list of patch or subset names, such as the patches whose cells are kept. Each
// change saves the whole list at path.
ColumnLayout {
    id: root

    property string path: ""
    property string title: ""
    property var words: []
    property string placeholder: qsTr("Patch name")

    spacing: 4

    function save(list) { MeshWorkflow.setCfMeshField(path, list) }

    Label {
        visible: root.title !== ""
        Layout.fillWidth: true
        text: root.title
        font.pixelSize: 11
        font.bold: true
        color: Style.textColor
        wrapMode: Text.Wrap
    }
    Repeater {
        model: root.words
        delegate: RowLayout {
            required property string modelData
            required property int index
            Layout.fillWidth: true
            spacing: 4
            Label {
                Layout.fillWidth: true
                text: modelData
                font.pixelSize: 11
                color: Style.textColor
                elide: Text.ElideRight
            }
            AppButton {
                text: qsTr("Remove")
                implicitHeight: 24
                onClicked: {
                    const list = root.words.slice()
                    list.splice(index, 1)
                    root.save(list)
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        TextField {
            id: newWord
            Layout.fillWidth: true
            implicitHeight: 26
            leftPadding: 6
            rightPadding: 6
            font.pixelSize: 11
            color: Style.white
            selectByMouse: true
            placeholderText: root.placeholder
            background: Rectangle { radius: 4; color: Style.fieldColor; border.color: newWord.activeFocus ? Style.highlightColor : Style.handleColor }
            onAccepted: {
                if (newWord.text.trim() !== "")
                    addButton.clicked()
            }
        }
        AppButton {
            id: addButton
            text: qsTr("Add")
            implicitHeight: 26
            enabled: newWord.text.trim() !== ""
            onClicked: {
                const list = root.words.slice()
                list.push(newWord.text.trim())
                root.save(list)
                newWord.text = ""
            }
        }
    }
}
