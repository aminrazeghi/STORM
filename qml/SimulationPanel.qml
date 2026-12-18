import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Simulation
import "."

// Writing and running the case: its steps and their states, where the run is, and how it
// ended; the residuals are in the graphs panel
ColumnLayout {
    id: root

    spacing: 6

    Label {
        Layout.fillWidth: true
        visible: Simulation.blockedReason !== ""
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.warningColor
        text: Simulation.blockedReason
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        AppButton {
            Layout.fillWidth: true
            text: qsTr("Run")
            enabled: !Simulation.running && Simulation.blockedReason === ""
            onClicked: Simulation.hasResults ? deleteResults.open() : Simulation.run(false)
        }
        AppButton {
            Layout.fillWidth: true
            text: qsTr("Continue")
            enabled: !Simulation.running && Simulation.blockedReason === "" && Simulation.hasResults
            onClicked: Simulation.run(true)
        }
        AppButton {
            Layout.fillWidth: true
            text: qsTr("Stop")
            enabled: Simulation.running
            onClicked: Simulation.stop()
        }
    }
    AppButton {
        Layout.fillWidth: true
        text: qsTr("Write Case Only")
        enabled: !Simulation.running && Simulation.blockedReason === "" || Simulation.blockedReason.indexOf("mesh") >= 0
        onClicked: Simulation.writeCase(false)
    }

    CaseStatusLabel { Layout.fillWidth: true }

    SectionTitle { title: qsTr("Steps") }
    Repeater {
        model: Simulation.steps
        RowLayout {
            required property var modelData
            Layout.fillWidth: true
            spacing: 6
            Rectangle {
                implicitWidth: 8
                implicitHeight: 8
                radius: 4
                color: ({ done: Style.successColor, running: Style.highlightColor, failed: Style.errorColor,
                          stale: Style.warningColor })[modelData.state] || Style.mutedText
            }
            Text {
                Layout.fillWidth: true
                text: modelData.label
                color: Style.white
                font.pixelSize: 11
                font.family: "monospace"
                elide: Text.ElideRight
            }
            Text { text: modelData.state; color: Style.mutedText; font.pixelSize: 10 }
        }
    }

    SectionTitle { title: qsTr("Progress") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("The residuals and the monitors are drawn in the graphs panel at the right (Show Graphs in the ribbon).")
    }
    Label {
        Layout.fillWidth: true
        visible: Simulation.residualFields.length > 0
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Time %1").arg(Number(Simulation.currentTime).toPrecision(6))
              + (Simulation.courantMax >= 0 ? qsTr(", Courant number up to %1").arg(Number(Simulation.courantMax).toPrecision(3)) : "")
              + (Simulation.interfaceCourantMax >= 0 ? qsTr(", at the interface %1").arg(Number(Simulation.interfaceCourantMax).toPrecision(3)) : "")
    }
    Label {
        Layout.fillWidth: true
        visible: Simulation.message !== ""
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Simulation.state === "failed" ? Style.errorColor : Simulation.state === "converged" ? Style.successColor : Style.textColor
        text: Simulation.message
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("Falling residuals are not proof of a converged or correct solution: check monitored quantities and the mesh's quality too.")
    }

    ConfirmDialog {
        id: deleteResults
        title: qsTr("Run from the start?")
        message: qsTr("The case has results. Running from the start deletes them, with postProcessing/. Continue runs on from the latest time instead.")
        confirmText: qsTr("Delete and Run")
        onAccepted: Simulation.run(false)
    }
}
