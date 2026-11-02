import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A section's less common settings, behind a blue button
ColumnLayout {
    id: root

    property bool open: false
    default property alias content: body.data

    Layout.fillWidth: true
    spacing: 6

    AppButton {
        Layout.fillWidth: true
        implicitHeight: 26
        primary: true
        text: (root.open ? "▾  " : "▸  ") + qsTr("Advanced")
        onClicked: root.open = !root.open
    }
    ColumnLayout {
        id: body
        Layout.fillWidth: true
        visible: root.open
        spacing: 6
    }
}
