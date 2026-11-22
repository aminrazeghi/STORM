import QtQuick
import QtQuick.Layouts
import "."

// What a Meshing section is for, in a sentence, and where it stands in the method's order
ColumnLayout {
    id: root

    // A meshingTools entry: group, step, and summary
    property var tool: null
    // How many sections the method's setup has before the optional ones
    property int setupSteps: 0

    visible: tool !== null && tool !== undefined && (tool.summary || "") !== ""
    spacing: 3

    Text {
        Layout.fillWidth: true
        visible: text !== ""
        text: {
            if (!root.tool)
                return ""
            switch (root.tool.group) {
            case "setup": return qsTr("Step %1 of %2 · needed").arg(root.tool.step).arg(root.setupSteps)
            case "optional": return qsTr("Step %1 · optional").arg(root.tool.step)
            case "advanced": return qsTr("Advanced · most meshes do without it")
            case "build": return qsTr("Acts on the mesh in the case")
            }
            return ""
        }
        color: Style.highlightColor
        font.pixelSize: 10
        font.bold: true
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 0.5
    }
    Text {
        Layout.fillWidth: true
        text: root.tool ? root.tool.summary || "" : ""
        color: Style.textColor
        font.pixelSize: 11
        wrapMode: Text.Wrap
    }
    Rectangle { Layout.fillWidth: true; Layout.topMargin: 4; implicitHeight: 1; color: Style.handleColor }
}
