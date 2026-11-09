import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// What is wrong with the setup, from PhysicsSetup: errors stop the case being written
ColumnLayout {
    id: root

    property var issues: []

    spacing: 3
    visible: issues.length > 0

    Repeater {
        model: root.issues
        Label {
            required property var modelData
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: modelData.severity === "error" ? Style.errorColor : modelData.severity === "warning" ? Style.warningColor : Style.mutedText
            text: (modelData.severity === "error" ? "✕ " : modelData.severity === "warning" ? "⚠ " : "ℹ ") + modelData.message
        }
    }
}
