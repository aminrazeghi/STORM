import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A path typed or browsed for in Preferences. `edited` gives what was typed once the
// field is left; `browse` asks the page to open its file dialog.
RowLayout {
    id: root

    property string path
    property string placeholder
    signal edited(string text)
    signal browse()

    Layout.fillWidth: true
    spacing: 6

    TextField {
        id: field
        Layout.fillWidth: true
        implicitHeight: 32
        text: root.path
        placeholderText: root.placeholder
        placeholderTextColor: Style.mutedText
        color: Style.white
        font.pixelSize: 12
        selectByMouse: true
        background: Rectangle { radius: 5; color: Style.fieldColor; border.color: field.activeFocus ? Style.highlightColor : Style.handleColor }
        onEditingFinished: root.edited(text)
        // Follows the setting, which may refuse or tidy what was typed
        Connections {
            target: root
            function onPathChanged() { field.text = root.path }
        }
    }
    AppButton {
        implicitWidth: 86
        implicitHeight: 32
        text: qsTr("Browse…")
        onClicked: root.browse()
    }
}
