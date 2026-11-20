import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// The file given on the command line, waiting for a project to be imported into
Rectangle {
    id: root
    property string file: ""
    signal dropRequested()

    implicitHeight: row.implicitHeight + 16
    radius: 6
    color: Style.panelColor
    border.color: Style.highlightColor

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 6
        spacing: 10
        Text {
            Layout.fillWidth: true
            text: qsTr("<b>%1</b> will be imported into the project you create or open.")
                  .arg(root.file.split("/").pop())
            textFormat: Text.StyledText
            color: Style.textColor
            font.pixelSize: 12
            elide: Text.ElideMiddle
            ToolTip.visible: hover.hovered
            ToolTip.text: root.file
            HoverHandler { id: hover }
        }
        ToolButton {
            text: "✕"
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Don't import it")
            onClicked: root.dropRequested()
        }
    }
}
