import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ShellRunner
import FoamJobRunner
import "."

Item {
    Layout.fillWidth: true

    property bool isVisible: false
    readonly property bool busy: ShellRunner.running || FoamJobRunner.running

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
        anchors.top: parent.top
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
            ProgressBar {
                id: progressBar
                width: 100
                height: 10
                visible: busy
                indeterminate: true
            }
            Text {
                text: "■ Abort"
                color: "#ff4444"
                font.pixelSize: 11
                visible: busy

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        ShellRunner.stop();
                        FoamJobRunner.cancel();
                    }
                }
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
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        visible: isVisible
        clip: true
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
