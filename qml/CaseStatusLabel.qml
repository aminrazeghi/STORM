import QtQuick
import QtQuick.Controls
import Simulation
import "."

// Whether the case's files follow the settings: they are rewritten shortly after each
// change, unless the setup has errors or a file was edited outside Ryujin
Label {
    wrapMode: Text.Wrap
    font.pixelSize: 10
    color: Simulation.caseStatus === "" ? Style.mutedText : Style.warningColor
    text: Simulation.caseStatus === "" ? qsTr("The case's files follow these settings.") : Simulation.caseStatus
}
