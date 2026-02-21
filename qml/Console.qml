import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ShellRunner
import "."

Column {
    Layout.fillWidth: true

    property bool isVisible: false

    Connections {
        target: ShellRunner
        function onOutputChanged() {
            isVisible = true;
            consoleTextArea.cursorPosition = consoleTextArea.length;
        }
    }

    Rectangle {
        id: header
        width: parent.width
        height: 20
        color: Style.headerColor

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10

            Text {
                anchors.centerIn: parent.centerIn
                text: "Console"
                color: Style.white
            }
            Item {
                Layout.fillWidth: true
            }
            Text {
                text: isVisible ? "▼ Hide" : "▲ Show Logs"
                color: Style.textColor
                font.pixelSize: 11

                MouseArea {
                    anchors.fill: parent
                    onClicked: isVisible = !isVisible
                }
            }
        }
    }

    Item {
        id: consoleArea
        width: parent.width
        height: isVisible ? 150 : 0
        clip: true

        Behavior on height {
            NumberAnimation {
                duration: 250
                easing.type: Easing.InOutQuad
            }
        }
        ScrollView {
            anchors.fill: parent
            clip: true

            background: Rectangle {
                color: Style.consoleBackground
            }

            TextArea {
                id: consoleTextArea
                width: parent.width
                wrapMode: Text.Wrap
                readOnly: true
                background: null
                color: Style.consoleText
                font.family: "Courier New"
                font.pixelSize: 14
                selectByMouse: true
                text: ShellRunner.output

                onTextChanged: {
                    cursorPosition = length;
                }
            }
        }
    }
}
