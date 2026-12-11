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

    // New output shows the Console, as before
    Connections {
        target: ShellRunner
        function onOutputAppended() { root.isVisible = true }
    }
    // Copy All goes through a text edit made only then, as a whole log in one is slow
    TextEdit { id: clipboardHelper; visible: false }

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
                implicitHeight: 18
                padding: 0
                visible: root.isVisible
                text: qsTr("Copy All")
                font.pixelSize: 10
                ToolTip.text: qsTr("Copies the last %1 lines shown; the case's logs folder has every program's whole output").arg(ShellRunner.lines.count)
                ToolTip.visible: hovered
                ToolTip.delay: 500
                onClicked: {
                    clipboardHelper.text = ShellRunner.lines.text()
                    clipboardHelper.selectAll()
                    clipboardHelper.copy()
                    clipboardHelper.text = ""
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
        // One item per line on screen: a TextArea of the whole log rebuilt all of its text
        // on every line a solver printed (ShellRunner.lines, ConsoleLines)
        ListView {
            id: consoleLines
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.isVisible
            clip: true
            model: ShellRunner.lines
            boundsBehavior: Flickable.StopAtBounds
            // Follows new lines while at the end; scrolled up, it stays where it is
            property bool following: true
            onMovementEnded: following = atYEnd
            onCountChanged: if (following) Qt.callLater(positionViewAtEnd)
            onHeightChanged: if (following) Qt.callLater(positionViewAtEnd)
            ScrollBar.vertical: ScrollBar {
                onPressedChanged: if (!pressed) consoleLines.following = consoleLines.atYEnd
            }
            delegate: TextEdit {
                required property var model
                width: consoleLines.width - 12
                text: model.text
                readOnly: true
                selectByMouse: true
                wrapMode: Text.Wrap
                color: Style.consoleText
                selectionColor: Style.highlightColor
                font.family: "monospace"
                font.pixelSize: 11
            }
        }
    }
}
