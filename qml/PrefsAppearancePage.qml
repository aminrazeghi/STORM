import QtQuick
import QtQuick.Layouts
import AppConfig
import "."

// Preferences' Appearance page: the theme
ColumnLayout {
    id: root

    required property var prefs
    Layout.fillWidth: true
    // A page with nothing shown takes no room
    visible: prefs.pageShown("appearance")
    spacing: 0

    readonly property var themes: [
        { id: "storm-dark",  label: "STORM Dark",  dark: true,  swatches: ["#1f232b", "#242a33", "#3988e8", "#e7ebf1"] },
        { id: "storm-light", label: "STORM Light", dark: false, swatches: ["#e9ecf1", "#f6f7f9", "#2f7de1", "#1f2630"] }
    ]

    PrefsSection {
        prefs: root.prefs
        page: "appearance"
        title: qsTr("Theme")
        Flow {
            Layout.fillWidth: true
            spacing: 12
            Repeater {
                model: root.themes
                PrefsThemeCard {
                    required property var modelData
                    theme: modelData
                    // Any name from an older version is the dark one
                    selected: (ConfigManager.theme === "storm-light") === (modelData.id === "storm-light")
                    onChosen: ConfigManager.theme = modelData.id
                }
            }
        }
        PrefsNote { text: qsTr("The panels, the 3D view, and its legends follow it.") }
    }
}
