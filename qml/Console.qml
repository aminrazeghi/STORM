import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ShellRunner
import FoamJobRunner
import "."

FloatingPanel {
    id: root

    property bool isVisible: true
    readonly property bool busy: ShellRunner.running || FoamJobRunner.running

    Connections {
        target: ShellRunner
        function onOutputChanged() {
            root.isVisible = true;
            consoleTextArea.cursorPosition = consoleTextArea.length;
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 7
        spacing: 5

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text { text: qsTr("CONSOLE"); color: Style.white; font.bold: true; font.pixelSize: 10 }
            Item { Layout.fillWidth: true }
            ProgressBar {
                Layout.preferredWidth: 100
                Layout.preferredHeight: 8
                visible: root.busy
                indeterminate: true
            }
            Text {
                text: root.busy ? qsTr("Running") : qsTr("No process running")
                color: root.busy ? Style.warningColor : Style.successColor
                font.pixelSize: 10
            }
            AppButton {
                implicitHeight: 20
                font.pixelSize: 10
                visible: root.busy
                text: qsTr("Abort")
                onClicked: {
                    ShellRunner.stop();
                    FoamJobRunner.cancel();
                }
            }
            ToolButton {
                implicitWidth: 24
                implicitHeight: 18
                padding: 0
                onClicked: root.isVisible = !root.isVisible
                ToolTip.text: root.isVisible ? qsTr("Hide") : qsTr("Show logs")
                ToolTip.visible: hovered
                ToolTip.delay: 500
                contentItem: Text {
                    text: root.isVisible ? "▾" : "▴"
                    color: Style.white
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor; visible: root.isVisible }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.isVisible
            clip: true

            TextArea {
                id: consoleTextArea
                wrapMode: Text.Wrap
                readOnly: true
                background: null
                padding: 0
                color: Style.consoleText
                selectionColor: Style.highlightColor
                font.family: "monospace"
                font.pixelSize: 11
                selectByMouse: true
                text: ShellRunner.output

                onTextChanged: {
                    cursorPosition = length;
                }
            }
        }
    }
}
