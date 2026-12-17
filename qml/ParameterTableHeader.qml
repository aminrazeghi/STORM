import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// The Parameters window's column titles, at the widths its rows use (in the parameters'
// table, the comment's column fills what is left)
Rectangle {
    id: root

    property var columns: []
    property var titles: []

    implicitHeight: 24
    color: Style.panelAltColor

    RowLayout {
        anchors.fill: parent
        // As the rows' own margins and padding
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 6
        Repeater {
            model: root.titles
            Label {
                required property string modelData
                required property int index
                Layout.preferredWidth: root.columns[index]
                Layout.fillWidth: root.titles.length > 3 && index === root.titles.length - 3
                text: modelData
                color: Style.mutedText
                font.pixelSize: 10
                font.letterSpacing: 0.5
                font.capitalization: Font.AllUppercase
                horizontalAlignment: modelData === qsTr("Value") ? Text.AlignRight : Text.AlignLeft
                elide: Text.ElideRight
            }
        }
        // A short table's columns keep their widths, as its rows' do
        Item { Layout.fillWidth: true; visible: root.titles.length <= 3 }
    }
}
