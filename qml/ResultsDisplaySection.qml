import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import "."

// Postprocessing's Colours & Legend: the solid colour, the colour map and its levels, and
// where the legends go and how they read (ResultsSettings, VtkViewport.setResultsStyle)
ColumnLayout {
    id: root

    readonly property var settings: ResultsSettings
    readonly property var swatches: ["#c8ccd6", "#8a929e", "#ffffff", "#4a90d9", "#e0a040", "#6cbf6c", "#d9534f", "#2f3540"]

    spacing: 4

    SectionTitle { title: qsTr("Solid colour") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("For what is coloured by Solid: the patches, the contour plane, or the streamlines.")
    }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: root.swatches
            delegate: ColourSwatch {
                colour: modelData
                chosen: root.settings.solidColour.toLowerCase() === modelData
                onClicked: root.settings.solidColour = modelData
            }
        }
        ColourSwatch {
            colour: root.settings.solidColour
            chosen: root.swatches.indexOf(root.settings.solidColour.toLowerCase()) < 0
            text: "…"
            ToolTip.text: qsTr("Another colour")
            ToolTip.visible: hovered
            ToolTip.delay: 400
            onClicked: colourDialog.open()
        }
    }

    SectionTitle { title: qsTr("Colours"); Layout.topMargin: 8 }
    ChoiceSettingRow {
        Layout.fillWidth: true
        label: qsTr("Colour map")
        value: root.settings.colourMap
        choices: ["rainbow", "coolToWarm"]
        labels: [qsTr("Rainbow (blue to red)"), qsTr("Cool to warm")]
        onEdited: function(text) { root.settings.colourMap = text }
    }
    SettingRow {
        Layout.fillWidth: true
        label: qsTr("Levels")
        hint: qsTr("Bands of colour between the minimum and the maximum, each one level, from 2 to 64")
        integer: true
        minimum: 2
        evaluates: false
        enabled: !root.settings.smoothColours
        value: root.settings.levels
        onEdited: function(n) { root.settings.levels = Math.max(2, Math.min(64, Math.round(n))) }
    }
    AppCheckBox {
        text: qsTr("Smooth colours, without bands")
        checked: root.settings.smoothColours
        onToggled: root.settings.smoothColours = checked
    }
    AppCheckBox {
        text: qsTr("Phase fractions in their phases' colours")
        checked: root.settings.phaseColours
        onToggled: root.settings.phaseColours = checked
        ToolTip.text: qsTr("A phase's fraction from the other phase's colour at 0 to its own at 1: its material's colour, water blue and air pale grey")
        ToolTip.visible: hovered
        ToolTip.delay: 400
    }

    SectionTitle { title: qsTr("Legend"); Layout.topMargin: 8 }
    ChoiceSettingRow {
        Layout.fillWidth: true
        label: qsTr("Orientation")
        value: root.settings.legendOrientation
        choices: ["vertical", "horizontal"]
        labels: [qsTr("Vertical"), qsTr("Horizontal")]
        onEdited: function(text) { root.settings.legendOrientation = text }
    }
    ChoiceSettingRow {
        Layout.fillWidth: true
        label: qsTr("Location")
        value: root.settings.legendLocation
        choices: ["left", "right", "bottom", "top"]
        labels: [qsTr("Left"), qsTr("Right"), qsTr("Bottom"), qsTr("Top")]
        onEdited: function(text) { root.settings.legendLocation = text }
    }
    ChoiceSettingRow {
        Layout.fillWidth: true
        label: qsTr("Numbers")
        value: root.settings.legendFormat
        choices: ["scientific", "fixed"]
        labels: [qsTr("Scientific (3.551e+01)"), qsTr("Fixed (35.51)")]
        onEdited: function(text) { root.settings.legendFormat = text }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("Each field shown has its legend: its name above, its unit below, and a label at the edge of each level, as many as fit.")
    }

    ColorDialog {
        id: colourDialog
        title: qsTr("Solid colour")
        selectedColor: root.settings.solidColour
        onAccepted: root.settings.solidColour = selectedColor.toString()
    }
}
