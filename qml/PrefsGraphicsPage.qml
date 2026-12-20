import QtQuick
import QtQuick.Layouts
import AppConfig
import "."

// Preferences' Graphics page: how the 3D view draws
ColumnLayout {
    id: root

    required property var prefs
    Layout.fillWidth: true
    // A page with nothing shown takes no room
    visible: prefs.pageShown("graphics")
    spacing: 0

    PrefsSection {
        prefs: root.prefs
        page: "graphics"
        title: qsTr("3D view")
        AppCheckBox {
            text: qsTr("Show the frame rate")
            font.pixelSize: 12
            checked: ConfigManager.showFrameRate
            onToggled: ConfigManager.showFrameRate = checked
        }
        PrefsNote {
            text: qsTr("For debugging: frames per second, each frame's render time, and the triangles drawn, in the view's lower right corner.")
        }
    }
}
