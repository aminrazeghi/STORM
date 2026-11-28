import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ShellRunner
import FoamJobRunner
import MeshWorkflow
import FluidDomain
import CadGeometry
import "."

FloatingPanel {
    id: root

    property bool isVisible: true
    // A stage of the Fluid Domain section (fluidx), which reports how far it is
    readonly property bool fluidBusy: FluidDomain.busy
    // Work of STORM's own on a worker: CAD turned into STL, STEP files read for the view
    readonly property bool converting: MeshWorkflow.busy && !FoamJobRunner.running && MeshWorkflow.stepLabel !== ""
    readonly property bool processBusy: ShellRunner.running || FoamJobRunner.running
    readonly property bool busy: processBusy || fluidBusy || converting || CadGeometry.loading
    readonly property string busyText: fluidBusy ? (FluidDomain.stage !== "" ? FluidDomain.stage : qsTr("Fluid domain"))
                                                   + "  " + Math.round(FluidDomain.progress * 100) + " %"
                                     : processBusy && MeshWorkflow.busy && MeshWorkflow.stepLabel !== "" ? MeshWorkflow.stepLabel
                                     : processBusy ? qsTr("Running")
                                     : converting ? MeshWorkflow.stepLabel
                                     : CadGeometry.loading ? qsTr("Reading CAD…") : ""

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
            Text {
                text: root.busy ? root.busyText : qsTr("No process running")
                color: root.busy ? Style.warningColor : Style.successColor
                font.pixelSize: 10
                elide: Text.ElideRight
                Layout.maximumWidth: 360
            }
            ProgressBar {
                Layout.preferredWidth: 140
                Layout.preferredHeight: 8
                visible: root.busy
                // fluidx says how far its stage is; the rest do not
                indeterminate: !root.fluidBusy || FluidDomain.progress <= 0
                from: 0
                to: 1
                value: root.fluidBusy ? FluidDomain.progress : 0
            }
            AppButton {
                implicitHeight: 20
                font.pixelSize: 10
                // Converting and reading CAD cannot be stopped
                visible: root.processBusy || root.fluidBusy
                text: qsTr("Abort")
                onClicked: {
                    if (root.fluidBusy)
                        FluidDomain.cancel();
                    if (root.processBusy) {
                        ShellRunner.stop();
                        FoamJobRunner.cancel();
                    }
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
